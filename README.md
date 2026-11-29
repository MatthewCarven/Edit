# Edit

A multi-window text editor for the terminal in the spirit of Borland's
Turbo C++ DOS IDE: a desktop of blue windows with double-line frames, a
menu bar, grey dialogs, green buttons, both modern and Borland keys.
Written in C++20 with no dependencies; one small `edit.exe`.

**Status: milestone 3 of 4 done** (see [PLAN.md](PLAN.md)). The Borland
desktop of windows, menus and dialogs (M2); Find and Replace, syntax colouring
for 16 languages, bookmarks, bracket matching, settings in edit.ini with your
own key bindings and recent files (M3 part 1); column blocks, several windows
on one file, a clipboard window, the last session reopened at start, recovery
of unsaved work when the console is closed, CJK and emoji at their real width,
and drag selections that keep scrolling (M3 part 2). M4, the Turbo C++
compile-and-run mode, is next.

Anything not yet tried by hand is listed in [TESTLOG.md](TESTLOG.md).

## Build

Needs Visual Studio 2022 or later with "Desktop development with C++".
`build.cmd` finds the compiler itself; no Developer Prompt needed.

```
build.cmd          release build: build\edit.exe
build.cmd debug    debug build
build.cmd test     unit tests (text buffer, encodings, undo, columns, ...)
build.cmd pty      end-to-end tests: drives edit.exe in a pseudo console
build.cmd all      all of the above
```

If `build\edit.exe` is running it can't be replaced; `set EDIT_OUT=build\edit-dev.exe`
first builds and tests that exe instead.

## Run

```
build\edit.exe [file...]
build\edit.exe --theme=dark notes.txt todo.txt
```

Each file opens in its own window. A file that doesn't exist yet opens
empty and is created on the first save. Started with no files named, Edit
reopens the windows that were open when it last closed. Press **F1** inside
Edit for the full key list, or **F10** for the menus. `--config=FILE` uses
another settings file.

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

## What it does today

- The desktop: any number of overlapping windows with drop shadows, each
  numbered 1-9. Drag a title to move a window, its bottom-right corner to
  resize, double-click the title (or F5) to zoom; Ctrl+F5 moves and resizes
  from the keyboard. Window menu: Tile, Cascade, New view, Close all, List.
- New view opens a second window on the same file (titled `name:1` and
  `name:2`). An edit in one shows at once in the other, and each window's
  cursor, selection, block and bookmarks stay on the same text. Closing one
  of them doesn't ask to save; closing the last one does.
- The last session: on exit Edit notes the open files, where their windows
  were and where each cursor was, and reopens them next time it starts with
  no files named. Options > Editor turns that off.
- Recovery: if the console window is closed (its X, or the terminal tab)
  with unsaved changes, Edit writes each modified file's text beside it as
  `name.edit-recover` (new, unnamed files go beside edit.ini) within the
  few seconds Windows allows. Opening the file again offers the changes
  back: Recover (one Undo goes back to the saved file), Discard, or Cancel.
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
- Find and Replace: plain text or regular expressions (ECMAScript, one
  line at a time), match case, whole words, backward, within the selection,
  from the cursor or the whole file. Replace asks at each match (Yes, No,
  All) or changes all at once as one Undo. `$1` and `\n` work in regex
  replacements.
- Syntax colouring in Borland C++ 3.1's colours (or VS Code-like in the dark
  theme) for C/C++, C#, Java, JavaScript/TypeScript, Python, Rust, Go, JSON,
  INI/TOML, batch files, PowerShell, shell, SQL, Markdown, XML/HTML and
  makefiles. Off and on in Options > Editor.
- Bookmarks 0-9 that follow the text as you edit, and the bracket pair at
  the cursor lit up, with a key to jump between them.
- Settings kept in `edit.ini` (in `%APPDATA%\Edit`, or beside `edit.exe`
  for a portable copy): Options, the theme, the last nine files (in the File
  menu) and a `[keys]` section to rebind any key, e.g. `F3 = SearchAgain`.
- Editing: insert/overwrite, smart Home, word movement, auto-indent,
  indent/unindent selected lines with Tab/Shift+Tab, Backspace removes an
  indent level, delete word/line, duplicate and move lines, go to line.
- Unlimited undo/redo, grouped sensibly: typing undoes a word at a time,
  a paste is always one step.
- The Windows clipboard, so copy and paste work with other programs.
  Windows Terminal's own paste (it takes Ctrl+V and Shift+Ins for itself)
  is recognised and inserted as a single paste, with no auto-indent.
- Edit > Show clipboard: a read-only window with the clipboard's text,
  kept up to date as the clipboard changes.
- Borland persistent blocks: mark with Ctrl+K B / K (or T for a word,
  L for a line), then copy, move, delete, indent or hide the block.
- Column blocks: Alt+Shift+arrows or Alt+drag select a rectangle, reaching
  past the ends of short lines; Ctrl+K N turns an ordinary selection into
  one (then Shift+arrows change it). Copy, Cut, Paste and Del work on it,
  and a column pastes back as a column (short lines padded with spaces),
  even through the terminal's own paste. Other programs get plain lines.
- Mouse: click, drag, double-click a word, triple-click a line, wheel,
  scroll bar arrows, clickable status-line hints. Dragging a selection past
  the window's edge keeps it scrolling while the button is held.
- Wide characters: CJK, Hangul, kana, fullwidth forms and emoji take two
  cells, as the terminal draws them, so the cursor and the rest of the line
  stay where they belong. (Combining accents and emoji sequences still count
  one cell per code point; see TODO.md.)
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
src/editor/     TextBuffer, Document (file I/O, undo, views sharing it,
                recovery files), EditorView, commands, screen columns and
                column blocks (columns.cpp), Searcher (search.cpp), syntax
                colouring (syntax.cpp)
src/app/        EditApp (main loop, menus, file and window commands),
                search_cmds.cpp (Find/Replace), Desktop (the windows),
                Keymap (with key and command names), Config (edit.ini)
src/util/       UTF conversions and character widths, file name patterns,
                INI reading
tests/          tests.cpp (unit), ptydrive.cpp (end-to-end via ConPTY)
```

`tests/ptydrive.cpp` runs `edit.exe` inside a Windows pseudo console (what
Windows Terminal itself uses), sends real key and mouse events, rebuilds the
screen from what Edit draws, and checks saved files byte for byte. It writes
`build\pty\snapshots.html` with every screen it captured, in colour. Its
one test of the real Windows clipboard runs only if the clipboard holds plain
text, and puts it back; the other clipboard tests set `EDIT_CLIPBOARD=private`,
which gives Edit a clipboard of its own. It points Edit at its own `edit.ini`
(through `EDIT_INI`) and checks at the end that the real one was never
touched. It closes the pseudo console the way a terminal closes a tab, to
test the recovery files.
