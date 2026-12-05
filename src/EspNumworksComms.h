#pragma once
#include <Arduino.h>
#include <EspUsbHost.h>
#include <vector>

enum DfuCommand { DFU_DNLOAD = 1, DFU_UPLOAD = 2, DFU_GETSTATUS = 3, DFU_CLEARSTATUS = 4, DFU_ABORT = 6 };
enum DfuState { DFUSTATE_IDLE = 2, DFUSTATE_DNLOAD_IDLE = 5, DFUSTATE_ERROR = 10 };
struct DfuStatus { uint8_t status; DfuState state; uint32_t pollMs; };

const uint32_t NW_SRAM_ADDR = 0x24000000;
const size_t NW_SRAM_SIZE = 220 * 1024;
const uint8_t NW_STORAGE_MAGIC[4] = {0xBA, 0xDD, 0x0B, 0xEE};
const size_t NW_STORAGE_SIZE = 42 * 1024;
const uint8_t ifc = 0;

extern EspUsbHost usb;
extern volatile uint8_t deviceAddress;
extern size_t DFU_DEVICE_BLOCK_SIZE;
extern size_t NW_STORAGE_ADDR;

bool dfuSetAltInterface(uint8_t alt);
uint16_t dfuGetDeviceTransferSize();
bool dfuGetStatus(DfuStatus &status);
bool dfuWaitState(DfuState waitFor);
bool dfuSendCommand(DfuCommand cmd);
bool dfuRead(size_t addr, uint8_t *out, size_t len);
bool dfuWrite(size_t addr, uint8_t *data, size_t len);
bool nwLocateStorage();
bool decodeNwScripts(uint8_t *data, std::vector<String> &scriptContents, std::vector<String> &scriptNames, std::vector<uint8_t> &scriptParams, size_t &got);
bool encodeNwScripts(std::vector<String> &scriptContents, std::vector<String> &scriptNames, std::vector<uint8_t> &scriptParams, uint8_t *out, size_t &got);
bool deleteScript(std::vector<String> &scriptContents, std::vector<String> &scriptNames, std::vector<uint8_t> &scriptParams, int i);