#!/usr/bin/env bash
# Build and install Scratch Pad for the current user.
# Usage: ./scripts/install.sh              build and install under ~/.local
#        ./scripts/install.sh --uninstall  remove installed files (notes stay in ~/Downloads/SCRATCHPAD/)
# Set PREFIX to install elsewhere, e.g. PREFIX=/usr/local ./scripts/install.sh
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SLUG="scratch-pad"
PREFIX="${PREFIX:-$HOME/.local}"
APPS="$PREFIX/share/applications"
ICONS="$PREFIX/share/icons/hicolor"

CMAKE=/usr/bin/cmake
[ -x "$CMAKE" ] || CMAKE=cmake

refresh() {
  if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$APPS" 2>/dev/null || true
  fi
  if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t "$ICONS" 2>/dev/null || true
  fi
}

if [ "${1:-}" = "--uninstall" ]; then
  rm -f \
    "$PREFIX/bin/$SLUG" \
    "$APPS/$SLUG.desktop" \
    "$ICONS/scalable/apps/$SLUG.svg" \
    "$PREFIX/share/licenses/$SLUG/LICENSE"
  rmdir "$PREFIX/share/licenses/$SLUG" 2>/dev/null || true
  refresh
  echo "Removed Scratch Pad from $PREFIX. Your notes stay in ~/Downloads/SCRATCHPAD/."
  exit 0
fi

if [ -n "${1:-}" ]; then
  echo "Unknown argument: $1" >&2
  exit 2
fi

"$ROOT/bin/build"
"$CMAKE" --install "$ROOT/build" --prefix "$PREFIX"
refresh

echo "Installed Scratch Pad to $PREFIX/bin/$SLUG"
case ":$PATH:" in
  *":$PREFIX/bin:"*) ;;
  *) echo "Note: $PREFIX/bin is not on your PATH; launch Scratch Pad from your app launcher or by its full path." ;;
esac
