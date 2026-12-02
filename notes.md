All for numoworks N0120 & ESP32-S3-devKitC

### DFU requests

|name|time spent|
|-|-|
|Get Status|200us|
|Set Address|1ms|
|My read func|4ms / 2048byte block|

### ESP32 S3
EspUsbHost receiving transfer limit non existant or high

Arduino limits loop() stack to 8KB by default

### Numworks storage

Block size - 2048 bytes

Reading memory actually only from 2nd block, 0 & 1 are reserved

Alt 0 - flash. Alt 1 - main memory

SRAM starts at `0x24000000` and it's 220KiB long

Scripts storage starts at some random point that you need TO FIND BY USING A MAGIC BYTE ON IT'S START AND END (0xEE0BDDBA) this is insane. And it's 42KiB long