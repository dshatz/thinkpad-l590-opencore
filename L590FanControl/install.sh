#!/bin/sh
# Run on the Mac:  sudo sh install.sh
set -e
cd "$(dirname "$0")"
clang -O2 -Wall -o l590fan l590fan.c -framework IOKit -framework CoreFoundation
mkdir -p /usr/local/bin
install -m 755 l590fan /usr/local/bin/l590fan
install -m 644 com.local.l590fan.plist /Library/LaunchDaemons/com.local.l590fan.plist
launchctl bootout system/com.local.l590fan 2>/dev/null || true
launchctl bootstrap system /Library/LaunchDaemons/com.local.l590fan.plist
echo "Installed. Log: /var/log/l590fan.log"
