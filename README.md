<div align="center">
  <img src="share/scratch-pad.svg" width="88" alt="Scratch Pad icon">
  <h1>Scratch Pad</h1>
  <p><strong>The one note that is always open.</strong></p>
  <p>No tabs, no title bar, no setup. Press a key, type, leave. Every note lands as a plain Markdown file.</p>

  <p>
    <img src="https://img.shields.io/badge/Arch%20%2F%20Hyprland-Omarchy%204.6-1793D1?style=flat-square&logo=arch-linux&logoColor=white" alt="Arch / Hyprland / Omarchy 4.6">
    <img src="https://img.shields.io/badge/Qt%206-Qt%20Quick%20%2F%20C%2B%2B20-41CD52?style=flat-square&logo=qt&logoColor=white" alt="Qt 6 / Qt Quick">
    <img src="https://img.shields.io/badge/Storage-Markdown-232326?style=flat-square" alt="Plain Markdown files">
    <img src="https://img.shields.io/badge/Network-none-232326?style=flat-square" alt="No network access">
    <img src="https://img.shields.io/badge/version-0.3.0-555555?style=flat-square" alt="Version 0.3.0">
  </p>
</div>

---

Most note apps start by asking where to put the note. Scratch Pad opens straight into a blank canvas with the cursor ready: the phone number someone is reading out, the command you need in an hour, or today's checklist. Every note saves cleanly as a Markdown file in `~/Downloads/SCRATCHPAD/`.

Built natively for Omarchy 4.6 in C++20 and Qt 6 / Qt Quick as a single fast binary. Hyprland owns the window border and titlebar; Scratch Pad draws the text, a quiet 32px status bar, and nothing else.

## Built for Omarchy 4.6

- **Live theme following.** Reads `~/.local/state/omarchy/current/theme/colors.toml` (light and dark palettes, aliases, and WCAG-contrasting foregrounds) and recolors live on theme switches with zero restart. Without Omarchy it falls back to a clean dark palette (`#0e0e10` / `#e6e6e9` / `#FFD60A`).
- **Live desktop typography and rounding.** Follows `~/.config/omarchy/shell.toml` `[font] base-size`, resolves the system monospace font via fontconfig, supports session zoom (`Ctrl+=`, `Ctrl+-`, `Ctrl+0`), and tracks Hyprland's `decoration:rounding` via its event socket (`configreloaded>>`) with no polling.
- **Live language and RTL mirroring.** Follows `~/.config/omarchy/language` with compiled-in catalogs (`src/i18n/`) and automatic right-to-left layout mirroring.
- **Native portal file chooser.** Opens external files through `org.freedesktop.portal.FileChooser` over D-Bus (routing directly to Omarchy's Folio chooser).
- **Single-instance focus.** Launching `scratch-pad` while it is already running raises the existing window instead of spawning duplicates.

## What it does

- **Starts fresh.** Every launch opens an empty note ready to type on frame 1. Previous notes remain saved on disk.
- **Files every note in `~/Downloads/SCRATCHPAD/`.** Saves as `dd-mm-yyyy-<first-line-slug>.md` (for example `01-12-2026-apikeys.md`) with atomic `0600` writes and symlink protection. Editing a note updates its file in place and renames it cleanly when the first line changes while keeping its original date prefix.
- **Recent notes switcher (`Ctrl+P`).** Instant keyboard-navigable overlay over `~/Downloads/SCRATCHPAD/*.md` that reopens earlier notes in place without creating duplicates.
- **Saves automatically.** Flushes after 10 seconds of idle time, when the window loses focus, and before closing. If a closing save fails, the window stays open and asks before discarding unsaved text.
- **Edits like an editor.** `Tab` / `Shift+Tab` indent or outdent lines, `Enter` preserves indentation and continues `-`, `*`, `+`, `1.`, and `- [ ]` lists, and undo (`Ctrl+Z`) survives every edit and external file replacement.
- **Non-focus-stealing find (`Ctrl+F`).** Replaces the status bar with a 36px find bar. Focus stays in the search field while `Enter` / `Shift+Enter` step through matches, and `Esc` or `Ctrl+Enter` closes find and places the cursor on the active match.
- **Headless CLI for scripts and agents.** Inspect or create notes with no display:
  - `scratch-pad list [--json]`
  - `scratch-pad read <fileName>`
  - `scratch-pad new [--stdin] [--json]`
- **Local and private.** Zero network access, zero telemetry, zero database lock-in.

## Keyboard

| Key | Action |
|---|---|
| `Ctrl+S` | Save note now |
| `Ctrl+Shift+S` | Save and copy the current file path |
| `Ctrl+N` | Flush current note and start a fresh empty note |
| `Ctrl+P` | Open or close the recent notes switcher |
| `Ctrl+O` | Open an external UTF-8 text file via portal (replaces note after confirmation; undoable with `Ctrl+Z`) |
| `Ctrl+F` | Open find bar (pre-fills single-line selection) |
| `Enter` / `Shift+Enter` | Next or previous match while find is open (keeps focus in find input) |
| `Alt+C` | Toggle case sensitivity while find is open |
| `Super+C` / `Ctrl+C` | Copy selection, or copy the entire note when nothing is selected |
| `Super+V` / `Ctrl+V` | Paste from clipboard |
| `Ctrl+Shift+C` | Copy the entire note |
| `Tab` / `Shift+Tab` | Indent or outdent the current line or selection |
| `Enter` | Preserve indent and continue `-`, `*`, `+`, `1.`, and `- [ ]` lists (empty item exits list) |
| `Ctrl+=` / `Ctrl+-` / `Ctrl+0` | Zoom editor font size in, out, or reset |
| `F6` | Switch focus between editor and status bar |
| `F1` / `Ctrl+?` | Show or hide the keyboard shortcuts overlay |
| `Ctrl+Q` / `Ctrl+W` | Save and close window |
| `Esc` | Unwind active dialog, overlay, find bar, or error banner and return focus to editor |

## Hyprland setup

Float Scratch Pad as a quick-access window in `~/.config/hypr/hyprland.lua`:

```lua
o.window({ class = "scratch-pad" }, { tag = "+floating-window" })
```

Bind a launcher key in Hyprland to `scratch-pad` to open or focus it from anywhere.

## Build, test, and install

### Dependencies (Arch Linux / Omarchy)

```bash
sudo pacman -S --needed base-devel cmake qt6-base qt6-declarative qt6-svg qt6-wayland xdg-desktop-portal
```

### Build and test

```bash
./bin/build
./bin/test -V
```

`bin/test` runs the full Qt Test suite offscreen (`QT_QPA_PLATFORM=offscreen`), covering theme parsing, note storage, editor helpers, i18n catalog completeness, and real QML window interaction with zero QML warnings.

### Install locally

```bash
./scripts/install.sh
```

Or install directly with CMake:

```bash
cmake --install build --prefix ~/.local
```

This installs `~/.local/bin/scratch-pad`, the `.desktop` entry, and the SVG icon so Scratch Pad appears in the Omarchy app launcher (`Super + Space`). Run `./scripts/install.sh --uninstall` to remove the local install while keeping your notes in `~/Downloads/SCRATCHPAD/`.
