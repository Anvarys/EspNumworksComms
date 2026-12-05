#include <EspUsbHost.h>
#include <vector>

#define DFU_SEND 0x21
#define DFU_RECEIVE 0xA1

EspUsbHost usb;
volatile uint8_t deviceAddress = ESP_USB_HOST_ANY_ADDRESS;
uint8_t ifc = 0;

enum DfuCommand { DFU_DNLOAD = 1, DFU_UPLOAD = 2, DFU_GETSTATUS = 3, DFU_CLEARSTATUS = 4, DFU_ABORT = 6};
enum DfuState { DFUSTATE_IDLE = 2, DFUSTATE_DNLOAD_IDLE = 5, DFUSTATE_ERROR = 10};
size_t DFU_DEVICE_BLOCK_SIZE = 2048;
struct DfuStatus {uint8_t status; DfuState state; uint32_t pollMs;};

const uint32_t NW_SRAM_ADDR = 0x24000000;
const size_t NW_SRAM_SIZE = 220 * 1024;

const uint8_t NW_STORAGE_MAGIC[4] = {0xBA, 0xDD, 0x0B, 0xEE};
const size_t NW_STORAGE_SIZE = 42 * 1024;
size_t NW_STORAGE_ADDR;

uint8_t currentData[NW_STORAGE_SIZE];
uint8_t newData[NW_STORAGE_SIZE];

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

bool dfuSingleRead(size_t addr, uint8_t *data, size_t length, size_t *got) {
  if (!dfuSetAddress(addr)) {Serial.println("set address didn't work during reading"); return false;}
  if (!usb.vendorControlTransfer(DFU_RECEIVE, DFU_UPLOAD, 2, ifc, data, length, got, deviceAddress) || *got < length) {
    Serial.printf("reading didn't work: asked %d, got %d\n", length, got);
    dfuSendCommand(DFU_ABORT);
    dfuSendCommand(DFU_CLEARSTATUS);
    return false;
  }
  dfuSendCommand(DFU_ABORT);

  return true;
}

bool dfuRead(size_t addr, uint8_t *out, size_t len) {
  DfuStatus s;
  if (!dfuGetStatus(s)) return false;
  if (s.state == DFUSTATE_ERROR) dfuSendCommand(DFU_CLEARSTATUS);
  else if (s.state != DFUSTATE_IDLE) dfuSendCommand(DFU_ABORT);
  if (!dfuWaitState(DFUSTATE_IDLE)) return false;

  uint8_t buf[DFU_DEVICE_BLOCK_SIZE];
  
  size_t total = 0;
  size_t got;

  while (total < len) {
    size_t want = min(len - total, DFU_DEVICE_BLOCK_SIZE);
    if (!dfuSingleRead(addr + total, buf, want, &got)) return false;
    memcpy(out + total, buf, want);
    total += want;
  }

  return true;
}

bool dfuWrite(size_t addr, uint8_t *data, size_t len) {
  DfuStatus s;
  if (!dfuGetStatus(s)) return false;
  if (s.state == DFUSTATE_ERROR) dfuSendCommand(DFU_CLEARSTATUS);
  else if (s.state != DFUSTATE_IDLE) dfuSendCommand(DFU_ABORT);
  if (!dfuWaitState(DFUSTATE_IDLE)) return false;

  uint8_t buf[DFU_DEVICE_BLOCK_SIZE];
  
  size_t total = 0;

  while (total < len) {
    size_t sending = min(len - total, DFU_DEVICE_BLOCK_SIZE);
    if (!dfuSetAddress(addr + total)) {Serial.println("set address didn't work during writing"); return false;}
    if (!usb.vendorControlTransfer(DFU_SEND, DFU_DNLOAD, 2, ifc, data + total, sending, nullptr, deviceAddress)) {
      dfuSendCommand(DFU_ABORT);
      dfuSendCommand(DFU_CLEARSTATUS);
      return false;
    }

    if (!dfuWaitState(DFUSTATE_DNLOAD_IDLE)) return false;
    dfuSendCommand(DFU_ABORT);

    total += sending;
  }

  return true;
}

bool nwLocateStorage() {
  const size_t size = NW_STORAGE_SIZE + 8 + DFU_DEVICE_BLOCK_SIZE;
  uint8_t *data = (uint8_t *)calloc(size, 1);
  if (!dfuRead(NW_SRAM_ADDR, data, size)) {
    free(data);
    return false;
  }

  size_t total = 0;
  size_t got;

  while (total + size < NW_SRAM_SIZE) {
    for (uint16_t i = 0; i < DFU_DEVICE_BLOCK_SIZE; i += 4) {
      if ( data[i] == NW_STORAGE_MAGIC[0] && NW_STORAGE_MAGIC[0] == data[NW_STORAGE_SIZE+i+4] &&
        data[i+1] == NW_STORAGE_MAGIC[1] && NW_STORAGE_MAGIC[1] ==  data[NW_STORAGE_SIZE+i+5] &&
        data[i+2] == NW_STORAGE_MAGIC[2] && NW_STORAGE_MAGIC[2] ==  data[NW_STORAGE_SIZE+i+6] &&
        data[i+3] == NW_STORAGE_MAGIC[3] && NW_STORAGE_MAGIC[3] ==  data[NW_STORAGE_SIZE+i+7] )
      {
        NW_STORAGE_ADDR = NW_SRAM_ADDR + total + i;
        free(data);
        return true;
      }
    }

    memmove(data, data + DFU_DEVICE_BLOCK_SIZE, size - DFU_DEVICE_BLOCK_SIZE);
    if (!dfuSingleRead(NW_SRAM_ADDR + size + total, data + size - DFU_DEVICE_BLOCK_SIZE, DFU_DEVICE_BLOCK_SIZE, &got)) {
      free(data);
      return false;
    }
    total += DFU_DEVICE_BLOCK_SIZE;
  }

  free(data);

  return false;
}

bool decodeNwScripts(uint8_t *data, std::vector<String> &scriptContents, std::vector<String> &scriptNames, std::vector<uint8_t> &scriptParams, size_t &got) {
  if (data[0] != NW_STORAGE_MAGIC[0] || data[1] != NW_STORAGE_MAGIC[1] || data[2] != NW_STORAGE_MAGIC[2] || data[3] != NW_STORAGE_MAGIC[3]) return false;

  size_t pos = 4;
  size_t recordSize;
  size_t separator = 0;
  got = 0;

  while (true) {
    if (pos+2 > NW_STORAGE_SIZE) {
      Serial.println("storage has no terminator");
      return false;
    }

    recordSize = data[pos] + (data[pos+1] << 8);
    if (recordSize == 0) {
      return true;
    }
    
    if (pos + recordSize > NW_STORAGE_SIZE) {
      Serial.printf("storage overflow %dth script, size: %d, pos: %d\n", got, recordSize, pos);
      return false;
    }

    for (size_t i = 2; i < recordSize; i++) {
      if (data[pos+i] == 0x00) {
        separator = i;
        break;
      }
    }

    if (separator == 0) {
      Serial.println("No separator between name and body");
      return false;
    }
    
    scriptNames.emplace_back(data+pos+2, separator-2);
    scriptParams.push_back(data[pos+separator+1]);
    scriptContents.emplace_back(data+pos+separator+2, recordSize-separator-1);

    got++;
    pos += recordSize;
  }
}

bool encodeNwScripts(std::vector<String> &scriptContents, std::vector<String> &scriptNames, std::vector<uint8_t> &scriptParams, uint8_t *out, size_t &got) {
  if (!(scriptContents.size() == scriptNames.size() && scriptNames.size() == scriptParams.size())) {
    return false;
  }

  memset(out, 0, NW_STORAGE_SIZE);
  memcpy(out, NW_STORAGE_MAGIC, 4);

  got = 4;
  uint16_t scriptsCount = scriptContents.size();
  uint16_t recordSize, nameSize, contentSize;

  for (uint16_t i = 0; i < scriptsCount; i++) {
    nameSize = scriptNames[i].length();
    contentSize = scriptContents[i].length();
    recordSize = 2 + nameSize + 1 + contentSize;

    if (recordSize + got > NW_STORAGE_SIZE-4) {
      got += recordSize;
      return true;
    }

    out[got] = recordSize & 0xFF; 
    out[got+1] = recordSize >> 8;
    scriptNames[i].getBytes(out+got+2, nameSize+1);
    out[got+nameSize+3] = scriptParams[i];
    scriptContents[i].getBytes(out+got+nameSize+4, contentSize+1);

    got += recordSize;
  }

  out[got] = 0x00;
  got++;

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

    scriptNames.push_back("test.py");
    scriptParams.push_back(false);
    scriptContents.push_back("print('hello world, this script was uploaded using numworks-manager-headless') ");

    if (!encodeNwScripts(scriptContents, scriptNames, scriptParams, newData, got)) {
      Serial.println("Couldn't encode scripts");
      return;
    }

    Serial.println("\nSuccessfully encoded new scripts");

    if (!dfuWrite(NW_STORAGE_ADDR, newData, NW_STORAGE_SIZE)) {
      Serial.println("Writing scripts didn't work");
      return;
    }

    Serial.println("Successfully written new scripts");

    if (!dfuRead(NW_STORAGE_ADDR, currentData, NW_STORAGE_SIZE)) {
      Serial.println("Reading scripts after writing didn't work");
      return;
    }

    Serial.println("Successfully read new scripts");

    std::vector<String> scriptContents2;
    std::vector<String> scriptNames2;
    std::vector<uint8_t> scriptParams2;
    size_t got2;

    if (!decodeNwScripts(currentData, scriptContents2, scriptNames2, scriptParams2, got2)) {
      Serial.println("Couldn't decode scripts after writing");
      return;
    }

    Serial.printf("\nSuccessfully ecoded %d scripts with the new one\n", got2);

    /*
    this is an example on how to delete a script

    scriptContents2.erase(scriptContents2.begin()+6);
    scriptNames2.erase(scriptNames2.begin()+6);
    scriptParams2.erase(scriptParams2.begin()+6);
    
    if (!encodeNwScripts(scriptContents2, scriptNames2, scriptParams2, newData, got)) {
      Serial.println("Couldn't encode scripts");
      return;
    }

    if (!dfuWrite(NW_STORAGE_ADDR, newData, NW_STORAGE_SIZE)) {
      Serial.println("Writing scripts didn't work");
      return;
    }

    */
  }
}