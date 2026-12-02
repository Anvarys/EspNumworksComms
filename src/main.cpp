#include <EspUsbHost.h>
#include <dfu.h>

#define DFU_SEND 0x21
#define DFU_RECEIVE 0xA1

EspUsbHost usb;
volatile uint8_t deviceAddress = ESP_USB_HOST_ANY_ADDRESS;
uint8_t ifc = 0;

enum DfuCommand { DFU_DNLOAD = 1, DFU_UPLOAD = 2, DFU_GETSTATUS = 3, DFU_CLEARSTATUS = 4, DFU_ABORT = 6};
enum DfuState { DFUSTATE_IDLE = 2, DFUSTATE_DNLOAD_IDLE = 5, DFUSTATE_ERROR = 10};
static size_t DFU_DEVICE_BLOCK_SIZE = 2048;
struct DfuStatus {uint8_t status; DfuState state; uint32_t pollMs;};

const uint32_t NW_SRAM_ADDR = 0x24000000;

volatile bool connected = false;
volatile bool ready = false;

bool dfuSetAltInterface(uint8_t alt) {
  if (!usb.vendorControlTransfer(0x01, 0x0B, alt, ifc, nullptr, 0, nullptr, deviceAddress)) return false;

  uint8_t active = 0xFF;
  size_t n = 0;
  if (usb.vendorControlTransfer(0x81, 0x0A, 0, ifc, &active, 1, &n, deviceAddress) && n == 1 && active == alt) { // verifying that alt actually changed
    return true;
  } else {
    return false;
  }
}

bool dfuGetStatus(DfuStatus &status) {
  uint8_t b[6];
  size_t size;

  if (!usb.vendorControlTransfer(DFU_RECEIVE, DFU_GETSTATUS, 0, ifc, b, 6, &size, deviceAddress) || size < 6) return false;

  status = { b[0], (DfuState)b[4], (uint32_t)(b[1] | (b[2] << 8) | ((uint32_t)b[3] << 16)) };
  return true;
}

bool dfuWaitState(DfuState waitFor) {
  DfuStatus s;
  for (int i = 0; i < 1000; i++) {
    if (!dfuGetStatus(s) || s.status != 0) return false;
    if (s.state == waitFor) return true;
    delay(s.pollMs);
  }
  return false;
}

bool dfuSendCommand(DfuCommand cmd) {
  return usb.vendorControlTransfer(DFU_SEND, cmd, 0, ifc, nullptr, 0, nullptr, deviceAddress);
}

bool dfuSetAddress(uint32_t addr) {
  uint8_t payload[5] = {
    DFU_SEND, (uint8_t) addr, (uint8_t)(addr >> 8), (uint8_t)(addr >> 16), (uint8_t)(addr >> 24)
  };

  if (!usb.vendorControlTransfer(DFU_SEND, DFU_DNLOAD, 0, ifc, payload, sizeof(payload), nullptr, deviceAddress)) return false;
  if (!dfuWaitState(DFUSTATE_DNLOAD_IDLE)) return false;
  if (!dfuSendCommand(DFU_ABORT)) return false;

  return dfuWaitState(DFUSTATE_IDLE);
}

bool dfuRead(size_t addr, uint8_t *out, size_t len) {
  DfuStatus s;
  if (!dfuGetStatus(s)) return false;
  if (s.state == DFUSTATE_ERROR) dfuSendCommand(DFU_CLEARSTATUS);
  else if (s.state != DFUSTATE_IDLE) dfuSendCommand(DFU_ABORT);
  if (!dfuWaitState(DFUSTATE_IDLE)) Serial.println("no idle");

  uint8_t buf[DFU_DEVICE_BLOCK_SIZE];

  uint32_t start = millis();

  size_t total = 0;

  while (total < len) {
    size_t want = min(len - total, DFU_DEVICE_BLOCK_SIZE);
    size_t got = 0;
    if (!dfuSetAddress(addr + total)) {Serial.println("set address didn't work during read"); return false;}
    if (!usb.vendorControlTransfer(DFU_RECEIVE, DFU_UPLOAD, 2, ifc, buf, want, &got, deviceAddress) || got < want) {
      Serial.printf("reading didn't work: asked %d, got %d\n", want, got);
      dfuSendCommand(DFU_ABORT);
      dfuSendCommand(DFU_CLEARSTATUS);
      return false;
    }
    dfuSendCommand(DFU_ABORT);
    memcpy(out + total, buf, want);
    total += want;
  }

  Serial.printf("Read %d bytes in %dms\n", total, millis()-start);

  usb.vendorControlTransfer(DFU_SEND, DFU_ABORT, 0, ifc, nullptr, 0, nullptr, deviceAddress);

  return true;
}

uint16_t dfuGetDeviceTransferSize() {
  uint8_t res[DFU_DEVICE_BLOCK_SIZE];
  size_t got = 0;

  if (!usb.vendorControlTransfer(0x80, 0x06, 0x0200, 0, res, sizeof(res), &got, deviceAddress)) {return 0;}

  for (size_t i = 0; i + 1 < got && res[i] >= 2; i += res[i]) {
    if (res[i+1] == 0x21 && res[i] >= 7 && i + 6 < got) {
      return res[i+5] | (res[i+6] << 8);
    }
  }
  
  return 0;
}
void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.println("ready in 2s");
  usb.onDeviceConnected([](const EspUsbHostDeviceInfo &device) { 
    Serial.printf("connected address=%u %04x:%04x \"%s\"\n", device.address, device.vid, device.pid, device.product);
    connected = true;
  });
  usb.onDeviceDisconnected([](const EspUsbHostDeviceInfo &device) {
    Serial.printf("disconnected address=%u %04x:%04x \"%s\"\n", device.address, device.vid, device.pid, device.product); 
    connected = false; ready = false;
  });
  delay(2000);
  usb.begin();
}

uint64_t lastUSBrestart = 0;

void loop() {
  if (connected & !ready) {
    dfuSendCommand(DFU_CLEARSTATUS);
    if (!dfuWaitState(DFUSTATE_IDLE)) Serial.println("honestly idk");
    if (!dfuSetAltInterface(1)) {Serial.println("alt 1 not working"); return;}
    else {
      DFU_DEVICE_BLOCK_SIZE = dfuGetDeviceTransferSize();
      if (DFU_DEVICE_BLOCK_SIZE == 0) {
        DFU_DEVICE_BLOCK_SIZE = 240;
      }
      Serial.printf("device block size: %d\n", DFU_DEVICE_BLOCK_SIZE);
      ready = true;
    }
  }

  if (!connected && millis() - lastUSBrestart > 3000) {
    Serial.println("usb restart");
    usb.end();
    usb.begin();
    lastUSBrestart = millis();
  }
  if (ready) {
    Serial.println("start seq");
    uint8_t *res = (uint8_t *)calloc(43008, 1);
    if (!dfuRead(0x2400657c, res, 43008)) {
      Serial.println("read didn't work");
    } else {
      Serial.printf("byte in int: %d\n", res[40000]);
    }
    free(res);
    delay(100000);
  }
}