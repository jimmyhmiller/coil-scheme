#!/bin/sh
# The JS grammar is a Coil reader. Keep its dependencies in a private
# build tree so preparing this target never writes to a sibling checkout.
set -eu
base=$(CDPATH='' cd -- "$(dirname "$0")/../.." && pwd)
out=$base/out/js/coil-frontend
source=${HL_ROOT:-"$base/../hl"}
revision=df229ac7c0d0fd5357445f0f6a7eba2e21ffb238
mkdir -p "$out"
temp=$(mktemp -d "$out/lang.XXXXXX")
trap 'rm -rf "$temp"' EXIT
git -C "$source" archive "$revision" packages/core packages/syntax >"$temp/source.tar"
tar xf "$temp/source.tar" -C "$temp"
patch --batch -s -p1 -d "$temp" <"$base/src/js/hl-current.patch"
mkdir -p "$out/hl"
cp -R "$temp/packages" "$out/hl/"
touch "$out/hl/.ready"
