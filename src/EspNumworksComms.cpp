/* https://github.com/Anvarys/numworks-manager-headless */
/* numworks-manager-headless Copyright (C) 2026 Anvarys */

#include <EspNumworksComms.h>

#define DFU_SEND 0x21
#define DFU_RECEIVE 0xA1

EspUsbHost usb;
volatile uint8_t deviceAddress = ESP_USB_HOST_ANY_ADDRESS;
size_t DFU_DEVICE_BLOCK_SIZE = 2048;
size_t NW_STORAGE_ADDR;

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
  size_t separator;
  got = 0;

  size_t nameSize, paramPos, contentSize;

  while (true) {
    separator = 0;

    if (pos+2 > NW_STORAGE_SIZE) {
      Serial.println("storage has no terminator");
      return false;
    }

    const uint8_t *rec = data + pos;
    recordSize = rec[0] | (rec[1] << 8);
    if (recordSize == 0) {
      return true;
    }
    
    if (pos + recordSize > NW_STORAGE_SIZE) {
      Serial.printf("storage overflow %dth script, size: %d, pos: %d\n", got, recordSize, pos);
      return false;
    }

    const uint8_t *nul = (const uint8_t *)memchr(rec + 2, 0, recordSize - 2);
    if (!nul || nul == rec + recordSize - 1) {
      Serial.println("no separator");
      return false;
    }

    nameSize = nul - (rec + 2);
    paramPos = 2 + nameSize + 1;
    contentSize = recordSize - paramPos - 1;

    String name(rec + 2, nameSize);
    if (name.endsWith(".py") && contentSize > 0 && rec[recordSize - 1] == 0) contentSize--;

    scriptNames.push_back(name);
    scriptParams.push_back(rec[paramPos]);
    scriptContents.emplace_back(rec + paramPos + 1, contentSize);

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
  uint16_t recordSize, nameSize, contentSize, endNul;

  for (uint16_t i = 0; i < scriptContents.size(); i++) {
    nameSize = scriptNames[i].length();
    contentSize = scriptContents[i].length();
    endNul = scriptNames[i].endsWith(".py") ? 1 : 0;
    recordSize = 2 + nameSize + 2 + contentSize + endNul;

    if (recordSize + got > NW_STORAGE_SIZE-4) {
      got += recordSize;
      return true;
    }

    out[got] = recordSize & 0xFF; 
    out[got+1] = recordSize >> 8;

    memcpy(out+got+2, scriptNames[i].c_str(), nameSize);
    out[got+nameSize+3] = scriptParams[i];
    memcpy(out+got+nameSize+4, scriptContents[i].c_str(), contentSize);

    got += recordSize;
  }

  got += 2;

  return true;
}

bool deleteScript(std::vector<String> &scriptContents, std::vector<String> &scriptNames, std::vector<uint8_t> &scriptParams, int i) {
  if (!scriptNames[i].endsWith(".py")) return false;
  scriptContents.erase(scriptContents.begin()+i);
  scriptNames.erase(scriptNames.begin()+i);
  scriptParams.erase(scriptParams.begin()+i);
  return true;
}