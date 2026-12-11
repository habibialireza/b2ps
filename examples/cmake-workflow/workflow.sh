#!/usr/bin/env bash
set -e
BUILD='build output'
cmake -S . -B "$BUILD"
cmake --build "$BUILD"
cmake -E chdir "$BUILD" ctest --output-on-failure
