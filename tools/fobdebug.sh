#!/bin/bash
# CyberFob OS debug page: open http://localhost:8765 (stop it before flashing). Needs pyserial: the ESP-IDF env has it.
source "$(dirname "$0")/idf-env.sh" || true
exec python3 "$(dirname "$0")/fobdebug.py"
