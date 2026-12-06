#!/bin/sh
# PC unit tests for the firmware's pure logic: NMEA, Pi packets, i-BUS,
# recorder CSV, settings upgrades and checks, drive ramp and reversing.
# Built with AddressSanitizer and UndefinedBehaviorSanitizer, so any read or
# write out of bounds or undefined arithmetic stops the run.
# Needs only g++ (Linux Mint: sudo apt install g++). Run: test/host/run_tests.sh
set -e
cd "$(dirname "$0")"
SRC=../../src
OUT=${TMPDIR:-/tmp}/rover-tests
g++ -std=c++17 -O1 -g -Wall -Wextra -Wno-unused-parameter \
    -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer \
    -I stubs -I $SRC \
    main.cpp test_nmea.cpp test_pkcheck.cpp test_ibus.cpp test_telrec.cpp test_settings.cpp test_drive.cpp \
    $SRC/nmea.cpp $SRC/pkcheck.cpp $SRC/telrec.cpp $SRC/names.cpp $SRC/settings_core.cpp $SRC/drive_logic.cpp \
    -o "$OUT"
"$OUT"
# Pi link protocol: firmware vs Python byte for byte, then the client against the simulator
python3 ../proto/cross_test.py
python3 ../proto/link_test.py | tail -1
