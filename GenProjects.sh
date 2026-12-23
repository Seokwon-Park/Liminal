#!/bin/sh
# Linux용 Makefile 생성. premake5와 X11 개발 패키지가 필요함
#   Ubuntu: sudo apt install g++ make libx11-dev libxrandr-dev libxi-dev libxcursor-dev
# 빌드:   make config=debug
# 테스트: xvfb-run -a sh -c 'openbox & Build/Bin/Debug/Liminal.Tests/Liminal.Tests'
set -e
cd "$(dirname "$0")"
premake5 --file=Standalone.lua gmake
