#!/usr/bin/env bash
set -e
python3 -c 'raise SystemExit(17)'
python3 record_argv.py reset
