#!/usr/bin/env bash
# Package the same binary the tests just exercised, with the per-user installer.
set -euo pipefail
cd "$(dirname "$0")/.."
[[ "$(uname -m)" == x86_64 ]]
version=$(./build/scratch-pad --version)
version=${version#scratch-pad }
[[ "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]
dir="scratch-pad-$version"
out="$dir-linux-x86_64.tar.gz"
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
mkdir "$stage/$dir"
install -m755 build/scratch-pad "$stage/$dir/"
strip --strip-unneeded "$stage/$dir/scratch-pad"
install -m755 scripts/install-release.sh "$stage/$dir/install.sh"
install -m644 README.md LICENSE share/scratch-pad.{svg,desktop} "$stage/$dir/"
install -Dm644 share/screenshot.png "$stage/$dir/share/screenshot.png"
tar --sort=name --owner=0 --group=0 --numeric-owner --mtime="@$(git log -1 --format=%ct)" \
    -C "$stage" -czf "build/$out" "$dir"
cd build
sha256sum "$out" > "$out.sha256"
sha256sum -c "$out.sha256"
