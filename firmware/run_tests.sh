#!/bin/sh
# Compile and run every firmware/test/test_*.cpp on the host. Works from any directory.
set -u
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
status=0
for src in "$here"/test/test_*.cpp; do
  name=$(basename "$src" .cpp)
  echo "== $name"
  if c++ -std=c++11 -Wall -Wextra -Werror -Wdouble-promotion \
       -I "$here/little_free_library" -I "$here/test" "$src" -o "$tmp/$name"; then
    "$tmp/$name" || status=1
  else
    status=1
  fi
done
exit $status
