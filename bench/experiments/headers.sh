#!/bin/sh
# Print an include path for historical candidates. Copy only shared files
# from the library so a missing trial header fails the build.
set -eu
dest=${1:?expected a build directory}/experiments
mkdir -p "$dest/fff"
cp include/fff/fff.h include/fff/api.h include/fff/parsed.h include/fff/pow10.h \
   include/fff/hex.h include/fff/short.h include/fff/swar.h include/fff/powers.inc \
   include/fff/format_grid.inc include/fff/format_powers.inc include/fff/format_quads.inc \
   bench/experiments/fff/* "$dest/fff/"
printf '%s\n' "$dest"
