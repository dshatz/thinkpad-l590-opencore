#!/bin/sh
# Run on the Mac:  sudo sh install-cpulimits.sh
# Needs VoltageShift.kext loaded by OpenCore. Sets the CPU thermal throttle point
# back to 100 C (firmware sets a 30 C TCC offset = 70 C) at boot and hourly.
set -e
cd "$(dirname "$0")"
mkdir -p /usr/local/bin
install -m 755 voltageshift /usr/local/bin/voltageshift
install -m 644 com.local.cpulimits.plist /Library/LaunchDaemons/com.local.cpulimits.plist
launchctl bootout system/com.local.cpulimits 2>/dev/null || true
launchctl bootstrap system /Library/LaunchDaemons/com.local.cpulimits.plist
echo "Installed. Undo: sudo launchctl bootout system/com.local.cpulimits; sudo rm /Library/LaunchDaemons/com.local.cpulimits.plist"
