# thinkpad-l590-opencore
OpenCore EFI for ThinkPad L590

## Tested on macOS 15.7.3 (Sequoia)
 - ThinkPad L590
 - **GPU**: Intel UHD Graphics 620
 - **CPU**: Intel(R) Core(TM) i5-8265U CPU @ 1.60GHz (Whiskey Lake)
 - **OpenCore**: 1.0.6
 - **SMBIOS**: MacBookPro15,2

## Before you boot
Serial number, MLB, SystemUUID and ROM in `config.plist` (`PlatformInfo > Generic`) are blank.
Generate your own with [GenSMBIOS](https://github.com/corpnewt/GenSMBIOS) for `MacBookPro15,2`.

## What works
 - Display, hardware acceleration
 - Brightness control (`SSDT-PNLF`)
 - Wifi via [itlwm](https://github.com/OpenIntelWireless/itlwm) + [HeliPort](https://github.com/OpenIntelWireless/HeliPort)
 - Ethernet (IntelMausi)
 - Touchpad and keyboard (VoodooPS2)
 - USB flashdrives
 - USB keyboard/mice
 - USB-C Video
 - Sleep
 - **Fans**, with a userspace fan daemon (see below)
 - **Full CPU performance**: throttle point raised from 70 C to 100 C, sustained power from ~15 W to ~25 W

## What doesn't work
 - Bluetooth
 - Sound
 - Some Apple things probably, but I don't care

## Fan control and CPU limits
The EC doesn't run the fan on its own under macOS, and the firmware caps the CPU at 70 C / ~15 W.
[`L590FanControl/`](L590FanControl/) has the fixes:

 - `l590fan`: fan curve daemon that talks to the EC through YogaSMC (`YogaSMC.kext` + `SSDT-ECRW-L590`)
 - `cpulimits`: resets the TCC offset with VoltageShift (`VoltageShift.kext`) so the CPU throttles at 100 C
 - `SSDT-PLMMIO-L590`: raises the MMIO PL1/PL2 copy so the MSR power limit actually applies

After the first boot into macOS:

```sh
cd L590FanControl
sudo sh install.sh             # fan daemon
sudo sh install-cpulimits.sh   # 100 C throttle point
```

Details, fan curve and how to check CPU state: [L590FanControl/README.md](L590FanControl/README.md).
