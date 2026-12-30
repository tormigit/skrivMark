# skrivMark

A tiny, fast Markdown editor for Windows. It opens `.md` files at once, lets you tick off checklists with a click, and never changes a part of the file you did not edit.

![Light theme](docs/light.png)
![Dark theme](docs/dark.png)

- Click `[ ]` in the text or the preview. Exactly one character changes in the file.
- Encoding, line endings and trailing spaces are kept as they were.
- The preview treats every file as untrusted: no scripts, no remote content.
- One `.exe` of about 1.5 MB. No network requests of its own, no telemetry.

## Download

Get `skrivmark.exe` from the Releases page and put it where you want it. There is no installer.

The file is not signed, so Windows may show a SmartScreen warning. Choose **More info** and **Run anyway**, or compare the SHA-256 on the release page with `Get-FileHash skrivmark.exe` first.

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
| Ctrl+N, Ctrl+O | New window, open |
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
| `skrivmark.exe "file.md"` | Opens the file. If it is already open, its window comes to the front |
| `skrivmark.exe --export-html "in.md" "out.html"` | Converts to one self-contained HTML file, without a window |
| `skrivmark.exe --register` / `--unregister` | Adds or removes the registration for the current user |
| `skrivmark.exe --version` | Prints the version |

| Exit code | Meaning |
|---|---|
| 0 | Done |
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

The result is `build\Release\skrivmark.exe`. `tests/ui/ui_tests.py` drives the real app and needs Python with `pillow` and `websockets`; set `APP_EXE` to the path of the `.exe`.

## Uninstall

Choose **Unregister skrivMark** in the menu, then delete the `.exe`, `%APPDATA%\skrivMark` (settings) and `%LOCALAPPDATA%\skrivMark` (preview data).

## Licence

MIT, see [LICENSE](LICENSE). Licences of the components: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
