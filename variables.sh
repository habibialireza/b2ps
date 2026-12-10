#!/usr/bin/env bash
set -e
IMAGE='build output/firmware.hex'
python3 record_argv.py program "$IMAGE"
python3 record_argv.py reset
