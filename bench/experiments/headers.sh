#!/bin/sh
# Print an include path for historical candidates. Copy only shared files
# from the library so a missing trial header fails the build.
set -eu
dest=${1:?expected a build directory}/experiments
detail=include/fff/detail
mkdir -p "$dest/fff/detail/cpp"
cp "$detail"/cpp/*.h "$dest/fff/detail/cpp/"
# The archived C kernels use flat includes and their own shuffle table.
cp include/fff/fff.h "$detail"/parse/hex.h "$detail"/parse/short.h \
   "$detail"/parse/swar.h "$detail"/tables/powers.inc "$detail"/tables/format_*.inc \
   bench/experiments/fff/* "$dest/fff/"
printf '%s\n' "$dest"
