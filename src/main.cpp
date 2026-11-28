#include <EspUsbHost.h>
#include <dfu.h>

#define DFU_SEND 0x21
#define DFU_RECEIVE 0xA1

EspUsbHost usb;
volatile uint8_t deviceAddress = ESP_USB_HOST_ANY_ADDRESS;
uint8_t ifc = 0;

enum { DFU_DNLOAD = 1, DFU_UPLOAD = 2, DFU_GETSTATUS = 3, DFU_CLEARSTATUS = 4, DFU_ABORT = 6};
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

bool dfuSetAddress(uint32_t addr) {
  uint8_t payload[5] = {
    0x21, (uint8_t) addr, (uint8_t)(addr >> 8), (uint8_t)(addr >> 16), (uint8_t)(addr >> 24)
  };

  if (!usb.vendorControlTransfer(DFU_SEND, DFU_DNLOAD, 0, ifc, payload, 5, nullptr, deviceAddress)) return false;
  delay(100);

  return usb.vendorControlTransfer(DFU_SEND, DFU_ABORT, 0, ifc, nullptr, 0, nullptr, deviceAddress);
}

size_t dfuSingleRead(uint8_t *out, size_t len, uint16_t offset) {
  size_t got = 0;
  if (!usb.vendorControlTransfer(DFU_RECEIVE, DFU_UPLOAD, 2+offset, ifc, out, len, &got, deviceAddress));
  return got;
}

bool dfuRead(size_t addr, uint8_t *out, size_t len) {
  DfuStatus s;
  if (!dfuGetStatus(s)) return false;
  if (s.state == DFUSTATE_ERROR) usb.vendorControlTransfer(DFU_SEND, DFU_CLEARSTATUS, 0, ifc, nullptr, 0, nullptr, deviceAddress);
  else if (s.state != DFUSTATE_IDLE) usb.vendorControlTransfer(DFU_SEND, DFU_ABORT, 0, ifc, nullptr, 0, nullptr, deviceAddress);

  dfuSetAddress(addr);

  size_t total = 0;
  while (total < len) {
    size_t want = min(len - total, DFU_BLOCK_SIZE);
    int got = dfuSingleRead(out + total, want, total / 8);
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
    uint8_t res[16];
    if (!dfuRead(0x24000000, res, 16)) Serial.println("cooked");
    Serial.println("success");
    Serial.println(res[8] << 24 + res[9] << 16 + res[10] << 8 + res[11]);
    delay(1000000);
  }
}