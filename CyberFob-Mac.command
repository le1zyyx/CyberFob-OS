#!/bin/bash
# CyberFob OS panel: flash the keychain, set it up. Opens docs/index.html in a browser that can talk to USB (Chrome, Edge...).
cd "$(dirname "$0")"
PAGE="$PWD/docs/index.html"
for app in "Google Chrome" "Microsoft Edge" "Chromium" "Brave Browser" "Arc" "Opera"; do
    if open -Ra "$app" 2>/dev/null; then open -a "$app" "$PAGE"; exit 0; fi
done
osascript -e 'display alert "You need Google Chrome" message "Safari cannot install the firmware. Download Chrome (its site opens now), then run this file again."'
open "https://www.google.com/chrome/"
