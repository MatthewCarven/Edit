# Edit

[![CI](https://github.com/MatthewCarven/Edit/actions/workflows/ci.yml/badge.svg)](https://github.com/MatthewCarven/Edit/actions/workflows/ci.yml)

A multi-window text editor for the Windows terminal, in the spirit of the
old DOS `edit` command and Borland's Turbo C++ IDE: a desktop of blue windows
with double-line frames and drop shadows, a menu bar, grey dialogs with green
buttons, and both modern keys (Ctrl+C, Ctrl+V, Ctrl+Z) and the WordStar/Borland
ones (Ctrl+K B, Ctrl+Q F, Shift+Ins). One small `edit.exe`, written from
scratch in C++20, with no installer and nothing else to carry around.

![Edit in the classic Borland theme: C++ and Python files tiled side by side, the Search menu open](docs/readme-classic.png)

![The dark theme with the Find dialog](docs/readme-dark.png)

## What it does

**Windows.** Any number of overlapping windows, numbered 1-9. Drag a title to
move one, its corner to resize it, double-click the title (or F5) to zoom.
F6 moves to the next window, Alt+1 to Alt+9 jumps straight to one, and the
Window menu tiles, cascades or lists them. Window > New view opens a second
window on the same file, kept in step as you type.

**Editing.** Unlimited undo and redo, grouped the way you'd expect (typing
undoes a word at a time). Auto-indent, smart Home, word movement, indent and
unindent whole lines with Tab and Shift+Tab, duplicate and move lines.
Borland's persistent blocks (Ctrl+K B ... Ctrl+K K) as well as ordinary
Shift-selection, and column blocks (Alt+Shift+arrows or Alt+drag) that paste
back as columns. Bookmarks 0-9 that stay with their text, and the matching
bracket lit up.

**Find and Replace.** Plain text or regular expressions, match case, whole
words, backwards, within the selection. Replace asks at each match or
changes them all as one Undo; `$1` and `\n` work in regex replacements.

**Syntax colouring** in Borland C++ 3.1's own colours, for C/C++, C#, Java,
JavaScript/TypeScript, Python, Rust, Go, JSON, INI/TOML, batch files,
PowerShell, shell scripts, SQL, Markdown, XML/HTML and makefiles.

**Files.** Each file keeps its encoding and line endings: UTF-8 (with or
without a BOM), UTF-16, or Windows-1252 for older text files, and CRLF, LF or
CR. Saves go to a temporary file first, so a failed save never leaves half a
file. A file dialog browses folders and drives and filters with patterns like
`*.txt;*.md`. If the terminal is closed with unsaved changes, Edit writes them
to a recovery file and offers them back next time. Started with no files
named, it reopens the windows you had open last time.

**The clipboard** is the Windows one, so copy and paste work with other
programs. Windows Terminal's own Ctrl+V paste is recognised and goes in as a
single paste (one Undo, no auto-indent).

**Looks.** Classic Borland blue or a dark theme, drawn in exact 24-bit colour
whatever your terminal's colour scheme is. Mouse support throughout; CJK and
emoji take their proper two cells.

**Settings** live in `edit.ini` (in `%APPDATA%\Edit`, or next to `edit.exe`
for a portable copy): the Options, the theme, the last nine files (listed in
the File menu), and a `[keys]` section where any key can be rebound, for
example `F3 = SearchAgain`. The file lists every command name.

## Getting it

Download `edit.exe` from the [latest release](https://github.com/MatthewCarven/Edit/releases/latest).
It's self-contained (the only DLLs it uses come with Windows), so put it
anywhere, such as a folder on your PATH. It needs Windows 10 (1809 or later)
or Windows 11. The exe isn't code-signed, so Windows SmartScreen may warn the
first time you run a downloaded copy ("More info", then "Run anyway").

To build it yourself you need Visual Studio 2022 or later with the "Desktop
development with C++" workload. `build.cmd` finds the compiler itself, so no
Developer Prompt is needed:

```
build.cmd
```

That makes `build\edit.exe`.

Edit works best in Windows Terminal but also runs in the classic console.
It's unrelated to Microsoft's own `edit` command; if your Windows has that
one, put this one first on your PATH or give it another name.

## Using it

```
edit [file...]
edit --theme=dark notes.txt todo.txt
```

Each file opens in its own window; a file that doesn't exist yet is created
when you first save it. Press **F1** for every key, or **F10** for the menus.

| | Modern | Borland |
|---|---|---|
| Save / Open | Ctrl+S / Ctrl+O | F2 / F3 |
| Save as | Ctrl+Shift+S, F12 | |
| Copy / Cut / Paste | Ctrl+C / Ctrl+X / Ctrl+V | Ctrl+Ins / Shift+Del / Shift+Ins |
| Undo / Redo | Ctrl+Z / Ctrl+Y | Alt+Backspace / Alt+Shift+Backspace |
| Select | Shift + movement, mouse drag | Ctrl+K B ... Ctrl+K K |
| Column block | Alt+Shift + arrows, Alt + drag | Ctrl+K N (then Shift + arrows) |
| Find / Replace / Search again | Ctrl+F / Ctrl+H / Ctrl+L | Ctrl+Q F / Ctrl+Q A / Ctrl+L |
| Bookmark set / go to | | Ctrl+K 0-9 / Ctrl+Q 0-9 |
| Matching bracket | Ctrl+] | Ctrl+Q [ |
| Menus | | F10, Alt+F / E / S / W / O / H |
| Next / previous window | | F6 / Shift+F6, Alt+1 ... Alt+9 |
| Window list | | Alt+0 |
| Zoom / move and resize | | F5 / Ctrl+F5 |
| Close window | Ctrl+W, Ctrl+F4 | Alt+F3 |
| Exit | | Alt+X |

Other options: `--config=FILE` uses another settings file, `--help` lists
them all.

## Status

Three of four milestones are done (see [PLAN.md](PLAN.md)): the editor core,
the Borland desktop, and the power-editing features above. Next is a Turbo
C++ mode: compile from a menu, a message window that jumps to each error,
run the program and look at its output.

It's a young program: everything is covered by automated tests, but not all
of it has been tried by hand yet. [TESTLOG.md](TESTLOG.md) is the checklist,
and [TODO.md](TODO.md) has the known gaps.

## Building and testing

```
build.cmd          release build: build\edit.exe
build.cmd debug    debug build
build.cmd test     unit tests
build.cmd pty      end-to-end tests
build.cmd all      all of the above
```

If `build\edit.exe` is running it can't be replaced; `set EDIT_OUT=build\edit-dev.exe`
first builds and tests that exe instead.

The end-to-end tests (`tests/ptydrive.cpp`) run `edit.exe` inside a Windows
pseudo console, the same machinery Windows Terminal uses. They send real key
and mouse events, rebuild the screen from what Edit draws (colours included),
and check saved files byte for byte; every screen they capture ends up in
`build\pty\snapshots.html`. They use their own `edit.ini` and a private
clipboard, check at the end that your real settings were never touched, and
borrow the real clipboard only if it holds plain text, putting it back after.
The screenshots above come from the same run: `tests\readme-shots.ps1` turns
them into PNGs.

GitHub Actions ([.github/workflows/ci.yml](.github/workflows/ci.yml)) builds
Edit and runs both test suites on every push and pull request, on a Windows
runner. Each run keeps the `edit.exe` it built and the captured test screens
as downloadable artifacts. Pushing a version tag publishes a release with
`edit.exe` and a zip attached:

```
git tag v0.4.0
git push origin v0.4.0
```

```
src/platform/   the Windows console: keys, mouse, paste bursts, output,
                clipboard, directory listing
src/tv/         a Turbo Vision-style framework: screen, themes, menus,
                dialogs and their controls, the file dialog, window layout
src/editor/     text buffer, documents (files, undo, shared views, recovery),
                the editor view, column blocks, search, syntax colouring
src/app/        the application: desktop, menus, commands, keymap, edit.ini
src/util/       UTF conversions and character widths, file patterns, INI
tests/          unit tests, end-to-end tests, the screenshot script
```

## Licence

MIT: see [LICENSE](LICENSE). Use it, change it, share it; keep the copyright notice.
