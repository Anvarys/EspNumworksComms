#include <EspUsbHost.h>
#include <dfu.h>

#define DFU_SEND 0x21
#define DFU_RECEIVE 0xA1

EspUsbHost usb;
volatile uint8_t deviceAddr = ESP_USB_HOST_ANY_ADDRESS;
uint8_t ifc = 0;

struct DfuStatus {uint8_t status, state; uint32_t pollMs;};

bool connected = false;

bool dfuGetStatus(DfuStatus &status) {
  uint8_t b[6];
  size_t size;

  if (!usb.vendorControlTransfer(DFU_RECEIVE, 3, 0, ifc, b, 6, &size, deviceAddr) || size < 6) return false;

  status = { b[0], b[4], (uint32_t)(b[1] | (b[2] << 8) | ((uint32_t)b[3] << 16)) };
  return true;
}

bool dfuWaitState(uint8_t waitFor) {
  DfuStatus s;
  for (int i = 0; i < 1000; i++) {
    if (!dfuGetStatus(s) || s.status != 0) return false;
    if (s.state == waitFor) return true;
    delay(s.pollMs);
  }
  return false;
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
    DfuStatus s;
    Serial.println(dfuGetStatus(s));
    delay(1000);
  }
}