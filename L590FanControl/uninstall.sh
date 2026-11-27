#!/bin/sh
# sudo sh uninstall.sh  -- fan is left at level 7 until reboot; CPU throttle point
# returns to the firmware's 70 C on next reboot. VoltageShift.kext stays in OpenCore.
launchctl bootout system/com.local.l590fan 2>/dev/null || true
launchctl bootout system/com.local.cpulimits 2>/dev/null || true
rm -f /Library/LaunchDaemons/com.local.l590fan.plist /usr/local/bin/l590fan
rm -f /Library/LaunchDaemons/com.local.cpulimits.plist /usr/local/bin/voltageshift
