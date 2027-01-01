#!/bin/bash
# Fabrique EcranPartage.asi. Usage : mod/fabriquer.sh [dossier de sortie] ; ESSAI=1 : avec l'essai global (jamais livré)
set -e; cd "$(dirname "$0")"; K=../../kit; S=$K/vicehook/SDK
"$K/zig/Scripts/python.exe" -m ziglang c++ -target x86_64-windows-gnu -std=c++17 -O2 -s -shared -DUNICODE -D_UNICODE -Wall -Wno-unused-function ${ESSAI:+-DESSAI} ${JOURNAL:+-DJOURNAL} \
  -I"$S/inc" ecranpartage.cpp "$S/lib/ViceHook.lib" -o "${1:-.}/EcranPartage.asi"
