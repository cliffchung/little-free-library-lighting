#!/bin/sh
# Compile and run every firmware/test/test_*.cpp on the host. Works from any directory.
# test_visfile runs lfl_visfile.h on the core's own LittleFS, so it needs that source (lfs.c,
# lfs.h, lfs_util.c, lfs_util.h): set LFS_SRC to its directory, or install the core in the
# Arduino IDE, whose copy is used by default. Without either it is skipped.
set -u
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
lfs_default="$HOME/Library/Arduino15/packages/Seeeduino/hardware/nrf52/1.1.13/libraries/Adafruit_LittleFS/src/littlefs"
lfs_src=${LFS_SRC:-$lfs_default}
have_lfs=1
for f in lfs.c lfs.h lfs_util.c lfs_util.h; do
  [ -f "$lfs_src/$f" ] || have_lfs=0
done
status=0
if [ -n "${LFS_SRC:-}" ] && [ $have_lfs -eq 0 ]; then
  echo "LFS_SRC=$LFS_SRC does not hold lfs.c, lfs.h, lfs_util.c and lfs_util.h"
  status=1
fi
flags="-std=c++11 -Wall -Wextra -Werror -Wdouble-promotion"
for src in "$here"/test/test_*.cpp; do
  name=$(basename "$src" .cpp)
  if [ "$name" = test_visfile ]; then
    if [ $have_lfs -eq 0 ]; then
      echo "skipped test_visfile (no lfs source; set LFS_SRC)"
      continue
    fi
    echo "== $name (lfs from $lfs_src)"
    # The core's lfs as the core builds it: asserts on.
    if cc -std=c99 -w -I "$lfs_src" -c "$lfs_src/lfs.c" -o "$tmp/lfs.o" &&
       cc -std=c99 -w -I "$lfs_src" -c "$lfs_src/lfs_util.c" -o "$tmp/lfs_util.o" &&
       c++ $flags -I "$here/little_free_library" -I "$here/test" -isystem "$lfs_src" "$src" \
         "$tmp/lfs.o" "$tmp/lfs_util.o" -o "$tmp/$name"; then
      "$tmp/$name" || status=1
    else
      status=1
    fi
    continue
  fi
  echo "== $name"
  if c++ $flags -I "$here/little_free_library" -I "$here/test" "$src" -o "$tmp/$name"; then
    "$tmp/$name" || status=1
  else
    status=1
  fi
done
exit $status
