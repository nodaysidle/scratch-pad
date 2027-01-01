#!/usr/bin/env bash
# Install the prebuilt Scratch Pad from a release archive for the current user.
# Usage: ./install.sh              install under ~/.local (binary, icon, launcher entry)
#        ./install.sh --uninstall  remove what it installed (notes stay in their folder)
# Set PREFIX to install elsewhere, for example PREFIX=/tmp/try ./install.sh
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SLUG="scratch-pad"
PREFIX="${PREFIX:-$HOME/.local}"
BIN="$PREFIX/bin/$SLUG"
APPS="$PREFIX/share/applications"
ICONS="$PREFIX/share/icons/hicolor"
LICENSES="$PREFIX/share/licenses/$SLUG"

refresh() {
  if command -v update-desktop-database >/dev/null 2>&1; then
    update-desktop-database "$APPS" 2>/dev/null || true
  fi
  if command -v gtk-update-icon-cache >/dev/null 2>&1; then
    gtk-update-icon-cache -q -t "$ICONS" 2>/dev/null || true
  fi
}

if [ "${1:-}" = "--uninstall" ]; then
  rm -f "$BIN" "$APPS/$SLUG.desktop" "$ICONS/scalable/apps/$SLUG.svg" "$LICENSES/LICENSE"
  rmdir "$LICENSES" 2>/dev/null || true
  refresh
  echo "Removed Scratch Pad from $PREFIX. Your notes stay in their folder."
  exit 0
fi
if [ -n "${1:-}" ]; then
  echo "Unknown argument: $1" >&2
  exit 2
fi

# Say what is missing now rather than failing at launch.
missing="$(ldd "$HERE/$SLUG" 2>&1 | grep -E 'not found' || true)"
if [ -n "$missing" ]; then
  echo "Scratch Pad cannot run on this system yet:" >&2
  echo "$missing" >&2
  echo "On Arch: sudo pacman -Syu --needed qt6-base qt6-declarative qt6-svg qt6-wayland xdg-desktop-portal" >&2
  exit 1
fi

install -Dm755 "$HERE/$SLUG" "$BIN"
install -Dm644 "$HERE/$SLUG.desktop" "$APPS/$SLUG.desktop"
install -Dm644 "$HERE/$SLUG.svg" "$ICONS/scalable/apps/$SLUG.svg"
install -Dm644 "$HERE/LICENSE" "$LICENSES/LICENSE"
refresh

echo "Installed Scratch Pad as $BIN"
case ":$PATH:" in
  *":$PREFIX/bin:"*) ;;
  *) echo "Note: $PREFIX/bin is not on your PATH; start it from your app launcher or by its full path." ;;
esac
