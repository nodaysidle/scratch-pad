<div align="center">
  <img src="share/scratch-pad.svg" width="128" alt="Scratch Pad icon">
  <h1>Scratch Pad</h1>
  <p><strong>The one note that is always open.</strong></p>
  <p>No tabs, no title bar, no setup. Press a key, type, leave. Every note lands as a plain Markdown file.</p>

  <p>
    <a href="https://github.com/nodaysidle/scratch-pad/releases/tag/v0.5.0"><img src="https://img.shields.io/badge/version-0.5.0-555555?style=flat-square" alt="Version 0.5.0"></a>
    <img src="https://img.shields.io/badge/Arch%20%2F%20Hyprland-Omarchy%204.6-1793D1?style=flat-square&logo=arch-linux&logoColor=white" alt="Arch / Hyprland / Omarchy 4.6">
    <img src="https://img.shields.io/badge/Qt%206-Qt%20Quick%20%2F%20C%2B%2B20-41CD52?style=flat-square&logo=qt&logoColor=white" alt="Qt 6 / Qt Quick / C++20">
    <img src="https://img.shields.io/badge/Storage-Markdown-232326?style=flat-square" alt="Plain Markdown files">
    <img src="https://img.shields.io/badge/Network-none-232326?style=flat-square" alt="No network access">
    <img src="https://img.shields.io/badge/license-MIT-blue?style=flat-square" alt="MIT">
  </p>
</div>

![Scratch Pad with a Markdown checklist](share/screenshot.png)

## Try it

- Press your launcher key: a blank note opens with the cursor ready. Type the phone number someone is reading out, the command you need in an hour, today's checklist.
- Close the window. The note is already saved as a Markdown file in your notes folder.
- Press `Ctrl+P` to reopen an earlier note from the recent notes switcher.

## Notes and files

Every launch starts blank. Click **Recent** or press **Ctrl+P** to search titles, filenames and complete note text in the background. Use the arrow keys and Enter to reopen a note. Click the star or press **Ctrl+B** in the list to pin it. During the session Scratch Pad remembers where you were editing.

**Ctrl+O now opens the selected file in place.** Scratch Pad saves your current draft before switching. If that save fails, the draft stays open. Use Ctrl+Shift+O to import a separate scratch note instead. Ctrl+Alt+O is the explicit replacement command and requires confirmation.

If another editor changes the file, saving pauses. Save your changes to a new file, reload the disk version or explicitly overwrite it. A recovery copy of a dirty note becomes your active file. Existing external files retain their ordinary permission bits, UTF-8 BOM and line ending convention. Mixed line endings are normalized.

The default folder is `~/Downloads/SCRATCHPAD`. Choose another with Ctrl+Shift+D. Existing notes stay where they are. Ctrl+Alt+D restores the default. The GUI and command line share this setting. Setting `SCRATCHPAD_DIR` overrides it for that process.

## Keyboard shortcuts

| Keys | Action |
| --- | --- |
| Ctrl+N · Ctrl+P | New note · Recent Notes |
| Ctrl+B in Recent Notes | Pin or unpin the selected note |
| Ctrl+O · Ctrl+Shift+O | Edit a file in place · Import as a new note |
| Ctrl+Alt+O | Replace the current contents from a file, with confirmation |
| Ctrl+S · Ctrl+Shift+S | Save now · Save and copy the path |
| Ctrl+Alt+S | Save a copy under a new filename |
| Ctrl+Shift+E | Open the containing folder |
| Ctrl+Shift+D · Ctrl+Alt+D | Choose the notes folder · Restore the default folder |
| Ctrl+F · Alt+C | Find within this note · Toggle match case |
| F3 · Shift+F3 | Next · Previous match |
| Ctrl+Return | Make a Markdown task or toggle its checkbox |
| Ctrl+T | Insert local date and time |
| Ctrl+D · Alt+Up/Down | Duplicate the current lines · Move them |
| Ctrl+Shift+F | Toggle focus mode |
| Ctrl+C · Ctrl+Shift+C | Copy selection or whole note · Always copy whole note |
| Ctrl+Z · Ctrl+Shift+Z | Undo · Redo |
| Ctrl+, · Ctrl++/- · Ctrl+0 | Font picker · Zoom · Clear temporary zoom |
| F6 · F1 | Switch focus · Keyboard shortcuts |
| Ctrl+W · Ctrl+Q | Save and close |

## Editor font

Click **Aa** beside **?** in the status bar or press `Ctrl+,`. Search your installed fonts, click a family to preview it in your note, and type a size or use **−** and **+** (9–32 px). Use **Mono** to show only fixed-width fonts. Recent choices appear near the top. **Done** keeps your changes and **Esc** restores the previous font and size.

Scratch Pad remembers your choices for all notes. The Markdown files and desktop settings stay unchanged.

- `Ctrl++` and `Ctrl+-` zoom temporarily. `Ctrl+0` returns to your saved size.
- **Reset** restores the system monospace font and Omarchy text size.

## Install

Arch Linux / Omarchy with current Qt 6. Download the [v0.5.0 archive](https://github.com/nodaysidle/scratch-pad/releases/download/v0.5.0/scratch-pad-0.5.0-linux-x86_64.tar.gz) and its [SHA-256 checksum](https://github.com/nodaysidle/scratch-pad/releases/download/v0.5.0/scratch-pad-0.5.0-linux-x86_64.tar.gz.sha256) into the same folder. Run these commands there to install or upgrade.

```bash
sudo pacman -S --needed qt6-base qt6-declarative qt6-svg qt6-wayland xdg-desktop-portal
sha256sum -c scratch-pad-0.5.0-linux-x86_64.tar.gz.sha256
tar xzf scratch-pad-0.5.0-linux-x86_64.tar.gz
./scratch-pad-0.5.0/install.sh
```

The installer replaces the previous copy in `~/.local` and keeps your notes and preferences. `./scratch-pad-0.5.0/install.sh --uninstall` removes it.

Or build it from source (this also needs `base-devel` and `cmake`):

```bash
git clone --branch main https://github.com/nodaysidle/scratch-pad.git
cd scratch-pad
./bin/build
./scripts/install.sh
```

Both ways install `~/.local/bin/scratch-pad`, the `.desktop` entry, and the SVG icon, so Scratch Pad appears in the Omarchy app launcher (`Super + Space`). Run `./scripts/install.sh --uninstall` to remove the local install; your notes stay in your notes folder.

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
  -> find        Ctrl+P searches local Markdown files in the chosen folder
```

Scratch Pad follows your live Omarchy theme, shell font size, and Hyprland rounding with no restart, and mirrors right-to-left layouts when your system language needs it. Launching it while it runs raises the existing window instead of spawning a duplicate.

## Privacy

| | |
| --- | --- |
| Storage | Plain Markdown files in `~/Downloads/SCRATCHPAD/`, by default, mode 0600, symlink-protected |
| Account | None |
| Telemetry | None |
| Network | None — zero network access, zero database lock-in |
| Keys | None needed |

## Known limits

- Arch Linux / Omarchy only; other distributions are untested.
- Notes are local UTF-8 text. The editor opens and saves up to 10 MiB. Use Save a copy to export a larger buffer before shortening it.
- Every launch starts a fresh empty note; reopen earlier notes with `Ctrl+P`.
- English, Danish and Arabic interface catalogs are bundled. Other languages fall back to English.

## Packaging

Run `bin/test` followed by `scripts/package-release.sh` on x86_64 Arch Linux. The archive and SHA-256 checksum appear in `build/`.

## Documentation

- [src/i18n/](src/i18n/) — compiled-in language catalogs
- [scripts/install.sh](scripts/install.sh) — local install and uninstall

## License

[MIT](LICENSE) — Copyright (c) 2026 Scratch Pad Contributors.
