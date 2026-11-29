#include <EspUsbHost.h>
#include <dfu.h>

#define DFU_SEND 0x21
#define DFU_RECEIVE 0xA1

EspUsbHost usb;
volatile uint8_t deviceAddress = ESP_USB_HOST_ANY_ADDRESS;
uint8_t ifc = 0;

enum DfuCommand { DFU_DNLOAD = 1, DFU_UPLOAD = 2, DFU_GETSTATUS = 3, DFU_CLEARSTATUS = 4, DFU_ABORT = 6};
enum DfuState { DFUSTATE_IDLE = 2, DFUSTATE_DNLOAD_IDLE = 5, DFUSTATE_ERROR = 10};
const size_t DFU_BLOCK_SIZE = 240;
struct DfuStatus {uint8_t status; DfuState state; uint32_t pollMs;};

bool connected = false;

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

  return true; // usb.vendorControlTransfer(DFU_SEND, DFU_ABORT, 0, ifc, nullptr, 0, nullptr, deviceAddress);
}

bool dfuRead(size_t addr, uint8_t *out, size_t len) {
  DfuStatus s;
  if (!dfuGetStatus(s)) return false;
  Serial.println("1");
  if (s.state == DFUSTATE_ERROR) dfuSendCommand(DFU_CLEARSTATUS);
  else if (s.state != DFUSTATE_IDLE) dfuSendCommand(DFU_ABORT);
  if (!dfuWaitState(DFUSTATE_IDLE)) Serial.println("no idle");
  Serial.println("2");
  if (!dfuSetAddress(addr)) {
    Serial.println("set address cooked");
    return false;
  }
  Serial.println("3");
  size_t total = 0;
  size_t block = 2;
  while (total < len) {
    size_t got = 0;
    //if (!usb.vendorControlTransfer(DFU_RECEIVE, DFU_UPLOAD, block))
    Serial.printf("got %d", got);
    total += got;
  }

  usb.vendorControlTransfer(DFU_SEND, DFU_ABORT, 0, ifc, nullptr, 0, nullptr, deviceAddress);

  return true;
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
    connected = false;
  });
  delay(2000);
  usb.begin();
}

uint64_t lastUSBrestart = 0;

void loop() {
  delay(10);

  if (!connected && millis() - lastUSBrestart > 3000) {
    Serial.println("usb restart");
    usb.end();
    usb.begin();
    lastUSBrestart = millis();
  }
  if (connected) {
    delay(1000);
    uint32_t start = millis();
    Serial.println("start seq");
    DfuStatus s;
    for (int i = 0; i < 100; i++) {
      dfuSetAddress(0x24000000+i);
    }
    Serial.println("end seq");
    Serial.println(millis()-start);
  }
}