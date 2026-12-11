#include <EspNumworksComms.h>

uint8_t currentData[NW_STORAGE_SIZE];
uint8_t newData[NW_STORAGE_SIZE];

volatile bool connected = false;
volatile bool ready = false;

void setup() {
  Serial.begin(115200);
  delay(2000);
  Serial.println("ready in 2s");
  usb.onDeviceConnected([](const EspUsbHostDeviceInfo &device) { 
    Serial.printf("connected address=%u %04x:%04x \"%s\" Serial=%s\n", device.address, device.vid, device.pid, device.product, device.serial);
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
volatile bool run = true;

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
  
  if (ready && run) {
    run = false;
    Serial.println("Testing capabilities");

    if (!nwLocateStorage()) {
      Serial.println("Unable to locate storage");
      return;
    } 
    
    Serial.printf("Storage located at %08X\n", NW_STORAGE_ADDR);

    if (!dfuRead(NW_STORAGE_ADDR, currentData, NW_STORAGE_SIZE)) {
      Serial.println("Reading storage didn't work");
      return;
    }

    Serial.println("Successfully read storage");

    std::vector<String> scriptContents;
    std::vector<String> scriptNames;
    std::vector<uint8_t> scriptParams;
    size_t got;

    if (!decodeNwScripts(currentData, scriptContents, scriptNames, scriptParams, got)) {
      Serial.println("Couldn't decode scripts");
      return;
    }

    Serial.printf("\nDecoded %d scripts:\n", got);

    for (int i = 0; i < got; i++) {
      Serial.printf("%s - %d bytes | Auto import: %s\n", scriptNames[i], scriptContents[i].length(), (scriptParams[i] & 1) ? "On" : "Off");
    }

    if (!encodeNwScripts(scriptContents, scriptNames, scriptParams, newData, got)) {
      Serial.println("Couldn't encode scripts");
      return;
    }

    for (int i = 19; i < 25; i++) {
      Serial.printf("%d: %d -> %d\n", i, currentData[i], newData[i]);
    }
    

    return;

    Serial.println("\nSuccessfully encoded scripts");

    if (!dfuWrite(NW_STORAGE_ADDR, newData, NW_STORAGE_SIZE)) {
      Serial.println("Writing scripts didn't work");
      return;
    }
  }
}