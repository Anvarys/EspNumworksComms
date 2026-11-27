#include <EspUsbHost.h>

EspUsbHost usb;
bool connected = false;

void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.println("ready in 2s");
  usb.onDeviceConnected([](const EspUsbHostDeviceInfo &device)
                          { Serial.printf("connected address=%u %04x:%04x \"%s\"\n",
                                          device.address, device.vid, device.pid, device.product); connected = true;});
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
}