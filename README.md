# Edit

A multi-window text editor for the terminal in the spirit of Borland's
Turbo C++ DOS IDE: a desktop of blue windows with double-line frames, a
menu bar, grey dialogs, green buttons, both modern and Borland keys.
Written in C++20 with no dependencies; one small `edit.exe`.

**Status: milestone 2 of 4** (see [PLAN.md](PLAN.md)). The Borland desktop:
any number of windows that move, resize, zoom, tile and cascade; menus; a
file dialog with a folder and drive browser; Options for the theme and tab
settings. Search, syntax colouring and saved settings arrive in M3.

## Build

Needs Visual Studio 2022 or later with "Desktop development with C++".
`build.cmd` finds the compiler itself; no Developer Prompt needed.

```
build.cmd          release build: build\edit.exe
build.cmd debug    debug build
build.cmd test     unit tests (text buffer, encodings, undo)
build.cmd pty      end-to-end tests: drives edit.exe in a pseudo console
build.cmd all      all of the above
```

## Run

```
build\edit.exe [file...]
build\edit.exe --theme=dark notes.txt todo.txt
```

Each file opens in its own window. A file that doesn't exist yet opens
empty and is created on the first save. Press **F1** inside Edit for the
full key list, or **F10** for the menus.

| | Modern | Borland |
|---|---|---|
| Save / Open | Ctrl+S / Ctrl+O | F2 / F3 |
| Save as | Ctrl+Shift+S, F12 | |
| Copy / Cut / Paste | Ctrl+C / Ctrl+X / Ctrl+V | Ctrl+Ins / Shift+Del / Shift+Ins |
| Undo / Redo | Ctrl+Z / Ctrl+Y | Alt+Backspace / Alt+Shift+Backspace |
| Select | Shift + movement, mouse drag | Ctrl+K B ... Ctrl+K K |
| Menus | | F10, Alt+F / E / S / W / O / H |
| Next / previous window | | F6 / Shift+F6, Alt+1 ... Alt+9 |
| Window list | | Alt+0 |
| Zoom / move and resize | | F5 / Ctrl+F5 |
| Close window | Ctrl+W, Ctrl+F4 | Alt+F3 |
| Exit | | Alt+X |

## What it does today

- The desktop: any number of overlapping windows with drop shadows, each
  numbered 1-9. Drag a title to move a window, its bottom-right corner to
  resize, double-click the title (or F5) to zoom; Ctrl+F5 moves and resizes
  from the keyboard. Window menu: Tile, Cascade, Close all, List.
- Menus (File, Edit, Search, Window, Options, Help) by F10, Alt+letter or
  mouse, with key shortcuts shown and items greyed when they can't apply.
  The status line follows what you're doing: key hints, the highlighted
  menu item's description, or the keys for the dialog in front.
- File dialog for Open and Save As: a list of folders, files and drives;
  Enter on a folder goes into it, a pattern like `*.txt;*.md` filters.
  Opening a file that's already open brings its window forward.
- "Save changes?" when closing a modified window and on exit (each file in
  turn, Cancel stays), Save all, and Options for the theme (Classic or Dark)
  and the tab size, tab characters and auto indent.
- Editing: insert/overwrite, smart Home, word movement, auto-indent,
  indent/unindent selected lines with Tab/Shift+Tab, Backspace removes an
  indent level, delete word/line, duplicate and move lines, go to line.
- Unlimited undo/redo, grouped sensibly: typing undoes a word at a time,
  a paste is always one step.
- The Windows clipboard, so copy and paste work with other programs.
  Windows Terminal's own paste (it takes Ctrl+V and Shift+Ins for itself)
  is recognised and inserted as a single paste, with no auto-indent.
- Borland persistent blocks: mark with Ctrl+K B / K (or T for a word,
  L for a line), then copy, move, delete, indent or hide the block.
- Mouse: click, drag, double-click a word, triple-click a line, wheel,
  scroll bar arrows, clickable status-line hints.
- Files keep their encoding and line endings: UTF-8 (with or without BOM),
  UTF-16 LE/BE, and Windows-1252 for anything that isn't valid UTF-8, with
  CRLF, LF or CR preserved. Saves go to a temporary file first, then replace
  the original, so a failed save never leaves a half-written file.
- Classic Borland and dark themes, drawn in exact 24-bit colour whatever
  your terminal's colour scheme.
- The console is restored on exit, on Ctrl+Break, on closing the window,
  and on a crash.

## Code

```
src/platform/   console_win32.cpp: keys, mouse, paste bursts, output, clipboard,
                directory listing
src/tv/         the Turbo Vision-style framework: screen, themes, menus
                (menu.cpp), control-based dialogs (dialog.cpp), the file
                dialog, ready-made message/input boxes (dialogs.cpp), and
                window arrangement (layout.cpp)
src/editor/     TextBuffer, Document (file I/O + undo), EditorView, commands
src/app/        EditApp (main loop, menus, file and window commands),
                Desktop (the windows), Keymap
src/util/       UTF conversions, file name patterns
tests/          tests.cpp (unit), ptydrive.cpp (end-to-end via ConPTY)
```

`tests/ptydrive.cpp` runs `edit.exe` inside a Windows pseudo console (what
Windows Terminal itself uses), sends real key and mouse events, rebuilds the
screen from what Edit draws, and checks saved files byte for byte. It writes
`build\pty\snapshots.html` with every screen it captured, in colour. It
borrows the clipboard only if it holds plain text, and puts it back.
