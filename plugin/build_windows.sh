#!/bin/bash
# Builds SecureYourMods.dll with MinGW-w64 (no Visual Studio needed): x86_64-w64-mingw32-g++, C++17,
# everything linked statically so the DLL only needs Windows' own system DLLs.
set -e
cd "$(dirname "$0")"
mkdir -p build
x86_64-w64-mingw32-g++ -std=c++17 -O2 -Wall -Wextra -shared -municode -D_WIN32_WINNT=0x0601 -DUNICODE -D_UNICODE \
  src/Plugin.cpp src/BackupCore.cpp src/Settings.cpp src/Json.cpp \
  -o build/SecureYourMods.dll \
  -static -static-libgcc -static-libstdc++ -Wl,--exclude-all-symbols -Wl,--no-insert-timestamp -s \
  -lshell32 -lole32 -luuid
echo "built build/SecureYourMods.dll"
