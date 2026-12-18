#!/bin/bash
set -e
cd "$(dirname "$0")"
exec make -f makefile_macos all-abis
