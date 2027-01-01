<div align="center">

<img src="docs/icon.png" width="96" alt="">

# skrivMark

**A tiny, fast Markdown editor for Windows.**<br>
Tick off checklists with a click. Leave everything else in the file untouched.

![Windows 10 and 11](https://img.shields.io/badge/Windows-10%20%7C%2011-55663f) ![Size 1.5 MB](https://img.shields.io/badge/size-1.5%20MB-55663f) ![Licence MIT](https://img.shields.io/badge/licence-MIT-55663f)

[Download](#download) · [Shortcuts](#shortcuts) · [Command line](#command-line) · [Build](#build)

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/dark.png">
  <img src="docs/light.png" width="820" alt="Three files open in tabs, with the Markdown text on the left and the preview on the right">
</picture>

</div>

## Why

Notepad opens fast but cannot tick a box. Larger editors can, but take their time and may tidy up your file on the way. skrivMark does the small job well:

| | |
|---|---|
| ✅ **Clickable checklists** | Click `[ ]` in the text or in the preview. It works in lists, quotes and tables, and shows progress such as "5 of 12". Double-click a box in the text to write in it. |
| 🧾 **Clean diffs** | A tick changes exactly one character. Encoding, line endings and trailing spaces stay as they were. |
| ⚡ **Fast** | Opens a 100 KB file in about 0.1 seconds on a fast desktop PC. |
| 🗂️ **Tabs** | Open several files at once. Files opened from Explorer land in the same window. |
| 🕘 **Picks up where you left off** | The files that were open last time come back. **Open recent** in the menu lists the last ten. |
| 🔒 **Safe preview** | Every file is treated as untrusted: no scripts, no remote content. |
| 📦 **One small file** | A single `.exe`. No installer, no telemetry, no network requests of its own. |

## Light and dark

The app follows Windows. To choose yourself, open the menu (☰) and pick **Theme**.

| Light | Dark |
|:---:|:---:|
| <img src="docs/light.png" alt="Light theme"> | <img src="docs/dark.png" alt="Dark theme"> |

<div align="center"><img src="docs/theme.png" width="420" alt="The menu with the Theme choices System, Light and Dark"></div>

## Download

Get `skrivmark.exe` from the Releases page and put it where you want it. There is no installer.

> [!NOTE]
> The file is not signed, so Windows may show a SmartScreen warning. You can compare the SHA-256 on the release page with `Get-FileHash skrivmark.exe`, then choose **More info** and **Run anyway**.

The app needs 64-bit Windows 10 or 11. The preview uses the Microsoft Edge WebView2 Runtime, which is part of Windows 11 and most Windows 10 machines. Editing works without it.

## Make it the default for .md

1. Open the menu and choose **Register skrivMark**.
2. In the Settings window that opens, choose skrivMark for `.md`.

Windows does not let an app do the second step for you.

## Shortcuts

| Keys | Action |
|---|---|
| Ctrl+Enter | Tick or untick the current line, or all selected lines |
| Enter | Continue a checklist; on an empty item, end it |
| Tab / Shift+Tab | Indent / outdent the selection |
| Ctrl+N, Ctrl+O | New tab, open one or more files (or click the empty bar next to the tabs for a new one) |
| Ctrl+Tab, Ctrl+Shift+Tab | Next tab, previous tab |
| Ctrl+W | Close the tab (or click it with the middle button) |
| Ctrl+S, Ctrl+Shift+S | Save, save as |
| Ctrl+Z, Ctrl+Y | Undo, redo |
| Ctrl+F, F3, Shift+F3 | Find, next, previous |
| Ctrl+Shift+V | Preview on or off |
| Ctrl+Alt+Left / Right | Move the divider |
| Ctrl+wheel | Zoom |
| F6 / Shift+F6 | Move between the editor, the header and the preview |
| F10 or Alt | Menu |

## Command line

These commands are stable, so other programs can rely on them.

| Command | Action |
|---|---|
| `skrivmark.exe "a.md" "b.md"` | Opens one or more files as tabs. If skrivMark is running, they open in that window, and this process ends at once |
| `skrivmark.exe --export-html "in.md" "out.html"` | Converts to one self-contained HTML file, without a window. Holds up to 256 MB of images |
| `skrivmark.exe --register` / `--unregister` | Adds or removes the registration for the current user |
| `skrivmark.exe --version` | Prints the version |

| Exit code | Meaning |
|---|---|
| 0 | Done, or handed over to the running window |
| 1 | Failed |
| 2 | Wrong arguments |
| 3 | The input file could not be read |
| 4 | The output file could not be written |

It is a windowed program, so a shell does not wait for it by itself. In PowerShell, use `Start-Process -Wait -PassThru` to get the exit code.

## Build

You need the Visual Studio 2022 Build Tools with the C++ workload and a Windows SDK. CMake downloads the pinned dependencies and checks their SHA-256.

```powershell
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The result is `build\Release\skrivmark.exe`. `tests/ui/ui_tests.py` drives the real app and needs Python with `pillow` and `websockets`; set `APP_EXE` to the path of the `.exe`. `python tests/ui/hidden.py ui_tests.py editor` runs a part of it on a hidden desktop, so that no windows are shown.

`tests/ui/hostile.py` attacks the app with fake DLLs, forged messages, locked files, a full disk and hostile Markdown. For the DLL part, build the target `plant` and set `PLANT` to the path of `plant.dll`. The target `fuzz` feeds random text to the parser, with AddressSanitizer.

## Uninstall

Choose **Unregister skrivMark** in the menu, then delete the `.exe`, `%APPDATA%\skrivMark` (settings and the list of recent files) and `%LOCALAPPDATA%\skrivMark` (preview data).

## About

skrivMark is made by Tormod Seljenes in Bergen, Norway, under the name seljeSoft. It is built with AI-assisted development (Claude Code).

- **Bugs and ideas:** open an issue in this repository
- **Work and other enquiries:** seljesoft@seljenes.no
- **Website:** [seljenes.no](https://seljenes.no)
- **GitHub:** [@tormigit](https://github.com/tormigit)
- **Discord:** [seljeSoft server](https://discord.gg/r7vZEFV9UF)
- **Support:** [buy me a coffee](https://buymeacoffee.com/seljesoft)

seljeSoft is a brand of Seljenes Konsult, org. no. 930 629 499.

## Licence

MIT, see [LICENSE](LICENSE). Licences of the components: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
