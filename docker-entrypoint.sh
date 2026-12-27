#!/bin/bash
set -e

git config --global --add safe.directory /app
mkdir -p output && cd output
python3 ../configure.py --enable-optimize --targets=x86
ambuild
