#!/bin/sh
# Linux와 macOS용 Makefile 생성. premake5가 필요함
#   Ubuntu: sudo apt install g++ make libx11-dev libxrandr-dev libxi-dev libxcursor-dev
#   macOS:  xcode-select --install
# 빌드:   make config=debug
# 테스트: Linux  xvfb-run -a sh -c 'openbox & Build/Bin/Debug/Liminal.Tests/Liminal.Tests'
#         macOS  Build/Bin/Debug/Liminal.Tests/Liminal.Tests
# Xcode 프로젝트가 필요하면 premake5 --file=Standalone.lua xcode4
set -e
cd "$(dirname "$0")"
premake5 --file=Standalone.lua gmake
