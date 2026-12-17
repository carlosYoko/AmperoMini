# Ampero Mini Firmware

## Project overview and source availability

This repository makes the two Keil application projects and the USB firmware packaging tool for Ampero Mini V2.2 available under a source-available license. MainDSP processes audio effects. MainMCU handles device control and the user interface. [MainDSP project](MainDSP/Project/MainDSP.uvprojx) · [MainMCU project](MainMCU/Project/MainMCU.uvprojx)

## Repository layout

```text
./
├── MainDSP/        DSP audio application, with its Keil project in Project/
├── MainMCU/        MCU control application, with the UI in GUI/ and the Keil project in Project/
├── Components/     Effects, drum machine, MIDI, tuner, and USB components
├── Drivers/        Codec, display, storage, and bus drivers
├── SDK/            Device support files, CMSIS, and middleware
└── Tools/          Algorithm conversion and USB firmware packaging tools
    ├── Bin/        MCU and DSP application images and factory resources
    └── Output/     Generated USB firmware packages
```

## Dependencies

Both projects use Keil µVision 5 and Arm Compiler 5.06 update 7. MainMCU uses emWin V5.38 and the tuner library at `Components/Tuner/tunerlib3.lib`.

## One-click USB firmware packaging

After building the `Firmware` target in both projects, double-click `Tools/pack_usb.cmd` on a Windows system with Python 3.8 or later. The script uses the newly built MCU and DSP images and the bundled factory resources to create a USB firmware package in `Tools/Output/`. [Packaging script](Tools/pack_usb.cmd)

## Firmware update

Visit the [Hotone website](https://www.hotone.com/) and select **Software** at the bottom of the page to download the PC editor for Ampero Mini. Install the editor and connect your Ampero Mini to the computer via USB. In the editor, start the firmware update, select the `.bin` package you just generated in `Tools/Output/`, and follow the prompts.

## License and project disclaimer

The project license governs use, modification, and distribution of the source code. Please read it together with the project disclaimer. [License](LICENSE) · [Disclaimer in English](DISCLAIMER_EN.md) · [Disclaimer in Chinese](DISCLAIMER_CN.md)
