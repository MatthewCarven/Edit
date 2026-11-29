# Edit — plan

A multi-window text editor for the terminal, in the spirit of Borland Turbo C++ 4.5's
DOS IDE. The program is called **Edit** (`edit.exe`); the folder is `CEdit Tui`.

Agreed with Matthew, 2026-11-29.

## Decisions

| Question | Choice | Why |
|---|---|---|
| Language | **C++20**, MSVC (Visual Studio 2026 Community, toolset 14.52) | Matches the name and the Turbo C++ roots; one small native exe, no dependencies |
| Foundation | **Our own framework**, Turbo Vision-shaped | Ours to shape; no third-party code to work around |
| Keys | **Both** CUA (Ctrl+C/X/V/Z, Shift+arrows) and Borland (Ctrl+Ins, Shift+Ins, Shift+Del, Ctrl+K/Ctrl+Q) | Modern muscle memory plus the real Borland feel; remappable later |
| Look | **Both themes**: Classic Borland (default) and Modern dark, switchable from Options | |
| Platform | Windows console first; platform layer kept thin so a Linux/ANSI backend can follow | |

`edit` isn't already a command on this machine (checked 2026-11-29), so `edit.exe` won't collide.
Microsoft's own "Edit" can be installed via winget. If it ever is, ours may need a different
exe name or a PATH order.

## Architecture

```
src/
  platform/   console_win32.cpp: raw input (keys, mouse, resize), screen output, clipboard
  tv/         the framework: ScreenBuffer, View, Group, Window, Desktop, MenuBar,
              StatusLine, Dialog, and controls (Button, InputLine, CheckBox, RadioButtons,
              ListBox, ScrollBar, Label)
  editor/     TextBuffer, UndoStack, EditorView, Search, Syntax
  app/        EditApp: commands, menus, keymap, themes, config, session
build.cmd     finds vcvars64 via vswhere, runs cl /std:c++20 /utf-8 /O2 /W4 /EHsc
```

**Views, as in Turbo Vision.** Everything on screen is a `View` with bounds, a draw method and
an event handler. As built (M2), the app owns a `Desktop` of edit windows (back to front; the
last is active), the `MenuBar` and the status line. Modal things (menus, dialogs, size/move
mode) are `ModalView`s run by one loop that draws the desktop underneath them. Events route:
- **Keyboard** goes to the modal view if one is up, else through the keymap to a command, else
  to the active window as typing.
- **Mouse** goes to the menu bar, the status line, or the topmost window under the pointer; a
  window frame handles move, resize, zoom and close itself.
- **Commands** (`Cmd`) are what keys, menus and status hints all produce, so every action exists
  once and can be bound to anything.
Dialogs are built from controls (`tv/dialog.h`: Label, InputField, Button, CheckBoxes,
RadioButtons, ListBox, StaticText) with Tab order, Alt+letter hot keys and a default button.

**Screen.** A grid of cells (code point + 24-bit colour). Each frame is drawn into a back
buffer, diffed against the last frame, and only changed runs are written, as VT sequences.
Exact Borland EGA colours whatever the terminal's scheme. Drop shadows recolour the cells beneath
a window.

**Text buffer.** `std::vector<std::u32string>`, one entry per line: simple to edit and index by
column, and fine for files into the tens of MB. Load/save as UTF-8 (BOM kept if present), with
each file's own line ending (CRLF or LF) detected and preserved. Wide (CJK/emoji) cell widths
come later.

**Undo.** A stack of insert/delete records with cursor state. Consecutive typing groups into one
step; every edit command (paste, block indent, replace-all) is one step.

**Clipboard.** The Windows clipboard (`CF_UNICODETEXT`), so copy/paste works with other apps.
Plus an internal copy for column blocks.

## Known hazards

- **Windows Terminal claims some keys before the app sees them.** By default it binds Ctrl+V and
  Ctrl+Shift+V to its own paste (the text arrives as typed keys, not as Ctrl+V), Ctrl+C to copy
  when the terminal has a selection, plus Alt+Enter, F11, Ctrl+Tab, Ctrl+Shift+T/W/F/P and Ctrl+=.
  Plan: detect a paste burst (or bracketed paste) and insert it as one undoable paste with
  auto-indent off. Keep the Borland keys (Shift+Ins etc.) as the always-works route. Avoid binding
  anything else Windows Terminal owns. Old conhost passes everything through.
- **Quick Edit mode** in conhost eats mouse clicks: switch it off at startup and restore it on exit.
- **Restore the console exactly on exit**: modes, cursor, screen contents and codepage, including
  after a crash (SetConsoleCtrlHandler plus an unhandled-exception filter).

## Milestones

Each is about one session; one at a time, per the working agreement.

### M1: the editor core, in one window (done 2026-11-29)
Also landed early: mouse (click, drag, double/triple click, wheel, scroll-bar arrows), Open and
Go to line prompts, the F1 help screen, duplicate/move line, and both themes (`--theme=dark`;
the Options menu switch is still M2). Tested end to end through ConPTY (`build.cmd pty`).
- Platform layer: input events, resize, double-buffered output, clipboard, clean restore
- TextBuffer + UndoStack (unlimited undo/redo)
- EditorView: arrows, Ctrl+arrows by word, Home/End, PgUp/PgDn, Ctrl+Home/End, Shift-selection,
  insert/overwrite, Tab/Shift+Tab, auto-indent, Backspace/Delete across lines
- Copy / Cut / Paste / Delete selection / Select All (both key schemes)
- Open (from the command line), Save, Save As (simple prompt for now); UTF-8 + line endings kept
- Status line: line:col, modified marker, INS/OVR, CRLF/LF, encoding
- Unit tests for TextBuffer and UndoStack (a small test exe, no framework)

### M2: the Borland desktop (done 2026-11-29)
Built as planned. Also: Save all, Options → Editor (tab size, tab characters, auto indent),
Help → About, several files on the command line, and opening a file that's already open
brings its window forward. The Search menu shows Find/Replace greyed until M3. Settings
aren't saved between runs yet (the config file is M3).
- Desktop with a textured background; multiple overlapping Windows with double-line frames, title,
  window number, close box `[■]`, zoom box `[↑]`, scroll bars, drop shadows
- Move/resize by mouse drag and by keyboard (Ctrl+F5); Zoom (F5), Next/Prev (F6/Shift+F6),
  Alt+1–9, Window list (Alt+0), Tile, Cascade, Close (Alt+F3), Close all
- Menu bar (File Edit Search Window Options Help) with Alt hotkeys and drop-downs; status bar of
  function-key hints that changes with context
- Dialog framework and controls; File Open / Save As dialog with a directory and drive browser;
  message boxes; "Save changes to X?" on close and on exit
- Themes: Classic and Dark, switch in Options → Colors

### M3: power editing (part 1 done 2026-11-29)
Split in two sessions (2026-11-29), it's the biggest milestone. **Part 1**: Find / Replace /
Search again, syntax highlighting, bookmarks, bracket matching, the config file (with key
overrides) and recent files. **Part 2**: column blocks, multiple views of one file, the
clipboard window, restoring the last session, a recovery file when the console is closed,
wide characters, drag auto-scroll.
- Find, Replace (match case, whole words, regex, direction, scope), Find Next F3, Go to line
- Mouse in the editor: click, drag-select, double-click word, triple-click line, wheel
- Column/block selection (Alt+drag, Alt+Shift+arrows); block indent/unindent; bookmarks
  (Ctrl+K 0–9 / Ctrl+Q 0–9); bracket matching; duplicate/move line
- Multiple views of one file (Window → New view), sharing one buffer
- Syntax highlighting: C/C++ first, then a simple table-driven scheme for others
- Clipboard window (Edit → Show clipboard), recent files, restore last session
- Config file (`edit.ini` beside the exe or in %APPDATA%): tab size, theme, keymap overrides

### M4: Turbo C++ mode
- Compile menu: run a configured build command per file type (cl, dotnet, python …)
- Message window: captures output, parses `file(line,col): error` styles, Enter jumps to it
- Run (Ctrl+F9), User screen (Alt+F5) to view the program's output
- Maybe: project files, a tools menu, an output pane that stays open

## Keymap

As built (`src/app/keymap.cpp`); rows marked *M3* are still planned.

| Action | Modern | Borland |
|---|---|---|
| Copy | Ctrl+C | Ctrl+Ins |
| Cut | Ctrl+X | Shift+Del |
| Paste | Ctrl+V (see hazard above) | Shift+Ins |
| Delete selection | Del, Ctrl+Del | Ctrl+K Y (block) |
| Undo | Ctrl+Z | Alt+Backspace |
| Redo | Ctrl+Y, Ctrl+Shift+Z | Alt+Shift+Backspace |
| Select | Shift+movement, mouse | Ctrl+K B / K (begin/end), T (word), L (line) |
| Block copy / move / hide / indent | | Ctrl+K C / V / H / I, U |
| Delete word left / right | Ctrl+Backspace / Ctrl+Del | Ctrl+T |
| Delete line / to end of line | Ctrl+Shift+Y | Ctrl+Q Y |
| Duplicate line, move line | Ctrl+D, Alt+Up/Down | |
| Save / Open / New | Ctrl+S / Ctrl+O / Ctrl+N | F2 / F3 |
| Save as | Ctrl+Shift+S, F12 | |
| Go to line | Ctrl+G | |
| Quick moves | Ctrl+Home/End, Ctrl+PgUp/PgDn | Ctrl+Q S D R C E X B K |
| Help / Exit | F1 | Alt+X |
| Menu | | F10, Alt+F / E / S / W / O / H |
| Zoom / Size-move | | F5 / Ctrl+F5 |
| Next / previous window | | F6 / Shift+F6 |
| Window 1-9 / window list | | Alt+1 ... Alt+9 / Alt+0 |
| Close window | Ctrl+W, Ctrl+F4 | Alt+F3 |
| Find / Replace / Again | Ctrl+F / Ctrl+H / Ctrl+L | Ctrl+Q F / Ctrl+Q A / Ctrl+L |
| Bookmarks set / go to | | Ctrl+K 0-9 / Ctrl+Q 0-9 |
| Matching bracket | Ctrl+] | Ctrl+Q [, Ctrl+Q ] |

Any key can be rebound in edit.ini's `[keys]` section (`Key = Command`, or `= None`);
the file lists every command name.

Choices made in M1:
- **Ctrl+Y is Redo**, not WordStar's delete-line, so delete line moved to Ctrl+Shift+Y.
- **Ctrl+Del** deletes the selection if there is one, otherwise the word to the right. A
  persistent Borland block is deleted only by Ctrl+K Y, so it can't vanish by accident.
- **F3 is Open** for now (Borland). In M2, when Find arrives, F3 may become Find Next
  (modern) with Open on Ctrl+O only: to decide then.
- Ctrl+W (close window) is free in conhost, but some terminals use it: to decide in M2.

Choices made in M2:
- **Ctrl+W closes the window** (and Ctrl+F4, as in Windows), beside Borland's Alt+F3. Windows
  Terminal doesn't bind Ctrl+W by default (its close-pane is Ctrl+Shift+W).
- **F3 stays Open** until Find arrives in M3.
- **Tile** picks columns and rows so each tile is about 3:1 in cells, so two windows go side
  by side on a wide terminal and one above the other on a tall one.
- **New windows step in one cell** from the last, all reaching the desktop's bottom right,
  so every title stays visible. The first window fills the desktop, and keeps filling it when
  the terminal is resized.
- **An untouched NONAME window gives way** to a file you open, as Turbo C++ did.
- **Exit asks about each modified file in turn**, front window first; Cancel at any point
  stays in Edit with nothing closed.

Choices made in M3 part 1:
- **F3 stays Open; Search again is Ctrl+L** (Borland). Anyone who wants F3 = Find next can
  put `F3 = SearchAgain` in edit.ini, and the end-to-end tests check that this works.
- **Regular expressions are ECMAScript (std::wregex), one line at a time.** Matches don't
  cross line breaks; `\n` in a replacement inserts one. MSVC's regex throws rather than
  crashing on patterns too complex for a long line; that line is then skipped.
- **Search wraps round** (with a status message) when starting from the cursor; Replace
  doesn't, so Change all never loops.
- **The Replace prompt moves out of the way** of the match it's asking about.
- **Syntax colouring is table-driven** with one state byte carried between lines (block
  comment, Python triple string, backtick string, Markdown fence), cached per document
  and invalidated from the first changed line.
- **edit.ini lives in %APPDATA%\Edit**, unless there's one beside edit.exe (portable) or
  `EDIT_INI` / `--config=` says otherwise. It's rewritten on Options changes and when a
  file is opened or saved (the recent list); `[keys]` lines are kept as written.
