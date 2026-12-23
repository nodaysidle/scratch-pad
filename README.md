<div align="center">
  <img src="share/scratch-pad.svg" width="128" alt="Scratch Pad icon">
  <h1>Scratch Pad</h1>
  <p><strong>The one note that is always open.</strong></p>
  <p>No tabs, no title bar, no setup. Press a key, type, leave. Every note lands as a plain Markdown file.</p>

  <p>
    <a href="https://github.com/nodaysidle/scratch-pad/releases/tag/v0.3.2"><img src="https://img.shields.io/badge/version-0.3.2-555555?style=flat-square" alt="Version 0.3.2"></a>
    <img src="https://img.shields.io/badge/Arch%20%2F%20Hyprland-Omarchy%204.6-1793D1?style=flat-square&logo=arch-linux&logoColor=white" alt="Arch / Hyprland / Omarchy 4.6">
    <img src="https://img.shields.io/badge/Qt%206-Qt%20Quick%20%2F%20C%2B%2B20-41CD52?style=flat-square&logo=qt&logoColor=white" alt="Qt 6 / Qt Quick / C++20">
    <img src="https://img.shields.io/badge/Storage-Markdown-232326?style=flat-square" alt="Plain Markdown files">
    <img src="https://img.shields.io/badge/Network-none-232326?style=flat-square" alt="No network access">
    <img src="https://img.shields.io/badge/license-MIT-blue?style=flat-square" alt="MIT">
  </p>
</div>

## Try it

- Press your launcher key: a blank note opens with the cursor ready. Type the phone number someone is reading out, the command you need in an hour, today's checklist.
- Close the window. The note is already saved as a Markdown file in `~/Downloads/SCRATCHPAD/`.
- Press `Ctrl+P` to reopen an earlier note from the recent notes switcher.

## Editor font

Click **Aa** beside **?** in the status bar or press `Ctrl+,`. Search your installed fonts, click a family to preview it in your note, and type a size or use **−** and **+** (9–32 px). Click **Done** to return to writing.

Scratch Pad remembers your choices for all notes. The Markdown files and desktop settings stay unchanged.

- `Ctrl++` and `Ctrl+-` zoom temporarily. `Ctrl+0` returns to your saved size.
- **Reset** restores the system monospace font and Omarchy text size.

## Install

Arch Linux / Omarchy. Download the [v0.3.2 archive](https://github.com/nodaysidle/scratch-pad/releases/download/v0.3.2/scratch-pad-0.3.2-linux-x86_64.tar.gz) and its [SHA-256 checksum](https://github.com/nodaysidle/scratch-pad/releases/download/v0.3.2/scratch-pad-0.3.2-linux-x86_64.tar.gz.sha256) into the same folder. Run these commands there to install or upgrade.

```bash
sudo pacman -S --needed qt6-base qt6-declarative qt6-svg qt6-wayland xdg-desktop-portal
sha256sum -c scratch-pad-0.3.2-linux-x86_64.tar.gz.sha256
tar xzf scratch-pad-0.3.2-linux-x86_64.tar.gz
./scratch-pad-0.3.2/install.sh
```

The installer replaces the previous copy in `~/.local` and keeps your notes and preferences. `./scratch-pad-0.3.2/install.sh --uninstall` removes it.

Or build it from source (this also needs `base-devel` and `cmake`):

```bash
git clone https://github.com/nodaysidle/scratch-pad.git
cd scratch-pad
./bin/build
./scripts/install.sh
```

Both ways install `~/.local/bin/scratch-pad`, the `.desktop` entry, and the SVG icon, so Scratch Pad appears in the Omarchy app launcher (`Super + Space`). Run `./scripts/install.sh --uninstall` to remove the local install; your notes stay in `~/Downloads/SCRATCHPAD/`.

No keys, no accounts, nothing to configure. Float it as a quick-access window in Hyprland and bind a launcher key to `scratch-pad`.

Verify it works:

```bash
./bin/test -V   # full Qt Test suite, offscreen, zero QML warnings
scratch-pad list --json
```

## How it works

```text
Press a key
  -> open        a blank note, cursor ready, on frame 1
  -> type        full editor: indent, lists, undo that survives external edits
  -> save        automatic after 10 s idle, on focus loss, and on close — atomic 0600 writes
  -> find        every note is a plain Markdown file in ~/Downloads/SCRATCHPAD/
```

Scratch Pad follows your live Omarchy theme, shell font size, and Hyprland rounding with no restart, and mirrors right-to-left layouts when your system language needs it. Launching it while it runs raises the existing window instead of spawning a duplicate.

## Privacy

| | |
| --- | --- |
| Storage | Plain Markdown files in `~/Downloads/SCRATCHPAD/`, mode 0600, symlink-protected |
| Account | None |
| Telemetry | None |
| Network | None — zero network access, zero database lock-in |
| Keys | None needed |

## Known limits

- Arch Linux / Omarchy only; other distributions are untested.
- Notes live in `~/Downloads/SCRATCHPAD/` — there is no sync and no custom folder yet.
- Every launch starts a fresh empty note; reopen earlier notes with `Ctrl+P`.
- No demo GIF or screenshot in the repo yet — one is on the way.

## Documentation

- [src/i18n/](src/i18n/) — compiled-in language catalogs
- [scripts/install.sh](scripts/install.sh) — local install and uninstall

## License

[MIT](LICENSE) — Copyright (c) 2026 Scratch Pad Contributors.
