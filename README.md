## EspNumworksComms

This library is made to communicate with a Numworks calculator using a ESP32 to send or receive data (mostly python scripts). For now only Numworks N0120 with ESP32-S3/STAMP-S3A have been tested, so no guardantee that it will work with others.

I created this mainly to learn about implementing DfuSe using generic USB calls and to build [cardworks](https://github.com/Anvarys/cardworks) - a numworks scripts manager using Cardputer ADV

## Implementing in your project

First add [EspUsbHost](https://github.com/tanakamasayuki/EspUsbHost) and EspNumworksComms to your project's dependencies, then you can use all the functions by including `<EspNumworksComms.h>` in your code

Example platformio.ini dependencies setup:

``` ini
lib_deps =
    https://github.com/tanakamasayuki/EspUsbHost
    https://github.com/Anvarys/EspNumworksComms
```

## Testing your setup functionality

First clone the repo

```
git clone https://github.com/Anvarys/EspNumworksComms
```

Then open it using VS Code with PlatformIO and Upload & Monitor with your ESP32 connected and look at the Serial output to know if all of the functions work with your setup.

Known issue: Sometimes if you start the ESP32-S3-DevkitC without plugging in the numworks beforehand then it might give you an error, in that case just click RST on your ESP32 and the issue should go away (this is not an issue on STAMP-S3A, which is the MCU of Cardputer ADV)