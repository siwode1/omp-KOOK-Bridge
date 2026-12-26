#!/usr/bin/env bash
set -euo pipefail

build_dir="$1"
name="$2"
version="$3"
version="${version#v}"
repo="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
case "$build_dir" in
  /*) ;;
  *) build_dir="$repo/$build_dir" ;;
esac

pkg="kook-bridge-$name-$version"
stage="$repo/artifacts/stage/$pkg"
rm -rf "$stage"
mkdir -p "$stage/components" "$stage/include" "$repo/artifacts"

cp "$build_dir/kook-bridge.so" "$stage/components/kook-bridge.so"
cp "$build_dir/pawno/include/kook-bridge.inc" "$stage/include/kook-bridge.inc"
cp "$repo/kook-command.inc" "$stage/include/kook-command.inc"
cp "$repo/README.md" "$repo/LICENSE" "$stage/"

tar -czf "$repo/artifacts/$pkg.tar.gz" -C "$repo/artifacts/stage" "$pkg"
echo "Created $repo/artifacts/$pkg.tar.gz"
