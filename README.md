# Edit

A text editor for the terminal in the spirit of Borland's Turbo C++ DOS IDE:
blue windows with double-line frames, grey dialogs, green buttons, both
modern and Borland keys. Written in C++20 with no dependencies; one small
`edit.exe`.

**Status: milestone 1 of 4** (see [PLAN.md](PLAN.md)). One editor window
with full editing, the Windows clipboard, undo/redo, Borland blocks, mouse
and file handling. Multiple windows and menus arrive in M2.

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
build\edit.exe [file]
build\edit.exe --theme=dark notes.txt
```

A file that doesn't exist yet opens empty and is created on the first save.
Press **F1** inside Edit for the full key list.

| | Modern | Borland |
|---|---|---|
| Save / Open | Ctrl+S / Ctrl+O | F2 / F3 |
| Save as | Ctrl+Shift+S, F12 | |
| Copy / Cut / Paste | Ctrl+C / Ctrl+X / Ctrl+V | Ctrl+Ins / Shift+Del / Shift+Ins |
| Undo / Redo | Ctrl+Z / Ctrl+Y | Alt+Backspace / Alt+Shift+Backspace |
| Select | Shift + movement, mouse drag | Ctrl+K B ... Ctrl+K K |
| Exit | | Alt+X |

## What it does today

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
src/platform/   console_win32.cpp: keys, mouse, paste bursts, output, clipboard
src/tv/         the Turbo Vision-style framework: screen, views, dialogs, themes
src/editor/     TextBuffer, Document (file I/O + undo), EditorView, commands
src/app/        EditApp (main loop, file commands), Keymap
tests/          tests.cpp (unit), ptydrive.cpp (end-to-end via ConPTY)
```

`tests/ptydrive.cpp` runs `edit.exe` inside a Windows pseudo console (what
Windows Terminal itself uses), sends real key and mouse events, rebuilds the
screen from what Edit draws, and checks saved files byte for byte. It writes
`build\pty\snapshots.html` with every screen it captured, in colour. It
borrows the clipboard only if it holds plain text, and puts it back.
