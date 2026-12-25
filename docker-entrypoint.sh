#!/bin/bash
set -e

git config --global --add safe.directory /app
cd build
python3 ../configure.py --enable-optimize --targets=x86
ambuild
