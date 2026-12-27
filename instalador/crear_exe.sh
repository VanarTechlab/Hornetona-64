#!/bin/sh
# crear_exe.sh : hace "Instalar Hornetona 64.exe" (hacen falta Go y x86_64-w64-mingw32-windres). Antes, base.bin y base.json:
#   go run . base ../hornetona64.z64 ../datos
cd "$(dirname "$0")" && x86_64-w64-mingw32-windres --preprocessor=cpp recursos.rc -O coff -o recursos_windows_amd64.syso &&
GOOS=windows GOARCH=amd64 go build -tags gui -trimpath -ldflags "-H=windowsgui -s -w" -o "Instalar Hornetona 64.exe" .
