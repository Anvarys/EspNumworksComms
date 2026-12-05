## numworks-manager-headless

This project is made to manage python scripts using an ESP32-S3, only Numworks N0120 with ESP32-S3-DevkitC (with 2 usb-c ports) has been tested, so no guardantee that it will work with others.

I created this mainly to learn about implementing DfuSe using generic USB calls and so that I could build [numworks-manager](https://github.com/Anvarys/numworks-manager) - an actual numworks manager using Cardputer ADV

Using this you can test if all the functions work for you numworks & ESP32-S3.

## Installing & Using it

First clone the repo

```
git clone https://github.com/Anvarys/numworks-manager-headless
```

Then open using VS Code with [PlatformIO](https://platformio.org/) and Upload & Monitor your ESP32-S3 to see if all of the functions work with your setup. Then you can just copy any of the functions to your open source project if you want to.

Known issue: Sometimes if you start the ESP32-S3 without plugging in the numworks beforehand then it might give you an error, in that case just click RST on your ESP32-S3 and the issue should go away