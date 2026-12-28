#!/usr/bin/env bash
# Make doom-data.bin from squashware's WAD files.
#   ./make_data.sh newdoom1_1lev.wad newdoom1.wad
# The first gives the level, the second only its music. Needs 64-bit Linux with
# git, python3, clang and gcc with 32-bit support (Ubuntu: clang gcc-multilib).
set -euo pipefail
[[ $# == 2 ]] || { sed -n 2,5p "$0"; exit 1; }
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
level="$(realpath "$1")" music="$(realpath "$2")"
sha256sum --status -c <<<"9558da252fdf822091845924457805cb0e3d1ab88699530acc64d1c83923c754  $level" \
    && sha256sum --status -c <<<"3906bc7b2cde2ddfd08848094bfe0b65b2d403fee10b94a3bb0a01ea5f90578a  $music" \
    || echo "NOTE: these WAD files are not the version this was tested with."
work="$here/work"; mkdir -p "$work"; cd "$work"

# The converter that turns a WAD into what the engine reads (Nicola Wrachien's mg21wadutil).
commit=166cb64539f8d23337e8c7d6e715f5069950905f
if [[ ! -d MG21DOOM ]]; then
    git init -q MG21DOOM
    git -C MG21DOOM remote add origin https://github.com/gbuzogany/MG21DOOM
fi
git -C MG21DOOM cat-file -e "$commit" 2>/dev/null || git -C MG21DOOM fetch -q --depth 1 origin "$commit"
git -C MG21DOOM checkout -q "$commit"
util=MG21DOOM/mg21wadutil
gcc -w -o wadutil "$util"/{main,wadfile,wadprocessor}.c
cp "$util/gbadoom.wad" .
./wadutil "$level" step1.wad
python3 "$here/pack.py" step1.wad step2.wad
python3 "$here/mkdata.py" step2.wad "$work" "$music"

cp doom-data.bin "$here/../flash/doom-data.bin"
if cmp -s doom/doom_data.h "$here/../firmware/doom/doom_data.h"; then
    echo "Done: flash/doom-data.bin fits the firmware source as it is."
else
    cp doom/doom_data.h "$here/../firmware/doom/doom_data.h"
    echo "Done: flash/doom-data.bin. firmware/doom/doom_data.h has changed too: build the firmware again."
fi
