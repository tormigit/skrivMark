# Changelog

This project uses [semantic versioning](https://semver.org).

## Unreleased

- Double-click a box in the text to write in it. A single click still ticks it.
- Click the empty bar next to the tabs to make a new file.

## 0.2.0

- Open recent in the menu: the last ten files, and Clear list.
- The files that were open when the app was closed are opened again at the next start, also when it is started with a file.

## 0.1.0

- Editor with Markdown highlighting, find, word wrap, line numbers and zoom.
- Tabs. Files opened later join the window that is already open.
- Checkboxes that toggle with a click or Ctrl+Enter, in lists, quotes and tables.
- Files keep their encoding, line endings and untouched text. Saving is atomic.
- Preview with clickable checkboxes, safe for untrusted files.
- Export to a self-contained HTML file, from the menu or the command line.
- Light and dark theme.
- Registration as a Markdown app for the current user.
- About and Buy me a coffee, at the bottom of the menu.
- Checked against hostile files and programs: `tests/ui/hostile.py` and `tests/fuzz.cpp`.
- Export leaves out images after the first 256 MB, so that a small file cannot fill the memory.
