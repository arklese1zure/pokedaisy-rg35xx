#!/bin/sh
# PokeDaisy's core in MiaUI's own player (minarch). Its saves are apart from the other emulators': Saves/PDGBC.
export PAK_PATH="$(dirname "$0")"
EMU_TAG=$(basename "$PAK_PATH" .pak)
CORE=pokedaisy_gbc
mkdir -p "$BIOS_PATH/$EMU_TAG" "$SAVES_PATH/$EMU_TAG"
CORE_FILE="$(cd "$PAK_PATH" && pwd)/${CORE}_libretro.so"
HOME="$USERDATA_PATH"
cd "$HOME"
exec minarch.elf "$CORE_FILE" "$1"
