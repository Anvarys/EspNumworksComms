only tested for numoworks N0120 (Epsilon v26) & ESP32-S3-devKitC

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

### Script structure

1. uint16 - length of the record
2. char8[] - script name 
3. 0x00 - name/body separator
4. Status byte - least important bit 0/1 means auto import or not in the shell and other bits are some internal flags (DO NOT TOUCH)
5. char8[] - script body
6. 0x00 - record terminator

and also at the end of the whole script storage there is an extra 0x00 to show the storage's terminator

Seemingly there are also some special scripts that you shouldn't touch or everything breaks...