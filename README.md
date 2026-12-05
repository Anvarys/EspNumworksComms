## EspNumworksComms

This library is made to communicate with a Numworks calculator using a ESP32 to send or receive data (mostly python scripts). For now only Numworks N0120 with ESP32-S3-DevkitC (with 2 usb-c ports) has been tested, so no guardantee that it will work with others.

I created this mainly to learn about implementing DfuSe using generic USB calls and to build [numworks-manager](https://github.com/Anvarys/numworks-manager) - a numworks scripts manager using Cardputer ADV

## Implementing in your project

WIP

## Testing your setup functionality

First clone the repo

```
git clone https://github.com/Anvarys/numworks-manager-headless
```

Then open examples/testing.cpp and Upload & Monitor your ESP32 and look at the logs to know if all of the functions work with your setup.

Known issue: Sometimes if you start the ESP32 without plugging in the numworks beforehand then it might give you an error, in that case just click RST on your ESP32 and the issue should go away