# WORKLOG

## 2026-11-29: planning session

Matthew asked for a multi-window terminal text editor with copy/paste, called **Edit**, that
might eventually work like Borland Turbo C++ 4.5's DOS IDE. We planned it together before
writing any code.

Toolchains on the laptop: Visual Studio 2026 Community 18.12 with MSVC 14.52 (cl.exe, x64),
.NET SDK 10.0.404 and 11.0.100, Python 3.14, Node. No gcc/clang/cmake/make on PATH. There's
no `edit` command on PATH, so the exe name is free.

Decisions (details in PLAN.md): C++20 with MSVC; our own Turbo Vision-style framework, no
third-party base; both modern and Borland key schemes; Classic Borland and Modern dark themes.
Four milestones of roughly one session each: M1 editor core, M2 Borland desktop, M3 power
editing, M4 Turbo C++ mode (compile, message window, run).

Flagged: the folder isn't a git repo yet. Hazard noted for M1: Windows Terminal takes Ctrl+V
for its own paste by default, so a paste arrives as typed keys. M1 detects a paste burst, and
Shift+Ins stays as the route that always works.

## 2026-11-29: M1, the editor core

Built M1 to the plan, plus a few things pulled forward because they were cheap: the mouse
(click, drag, double/triple click, wheel, scroll-bar arrows, clickable status hints), Open
and Go to line prompts, the F1 help screen, duplicate/move line, and both themes
(`--theme=dark`).

Shape of it: `src/platform` (Windows console in, VT out), `src/tv` (screen buffer, views,
dialogs, themes), `src/editor` (TextBuffer, Document with undo, EditorView), `src/app`
(main loop, keymap, file commands). About 4,350 lines, plus 1,080 of tests. Clean at /W4.

Decisions made along the way:
- Output is VT sequences with 24-bit colour, not WriteConsoleOutput. The Borland EGA
  colours come out exactly whatever the terminal's scheme is, it's the same path a Linux
  backend would use, and the alternate screen gives the shell's screen back on exit.
  Input stays Win32 (ReadConsoleInputW) for exact keys and mouse.
- Windows Terminal's Ctrl+V/Shift+Ins paste arrives as a burst of key events. A read that
  holds two or more different text keys and nothing else is taken as a paste (a person
  can't type two characters between reads). It goes in as one undo step, no auto-indent.
- Files that aren't valid UTF-8 are read as Windows-1252, with the five undefined bytes
  mapped to C1 code points, so any byte string round-trips exactly. A test checks all 256.
- Ctrl+Y is Redo; WordStar's delete-line moved to Ctrl+Shift+Y. Ctrl+Del deletes the
  selection or the word right, never a persistent block (Ctrl+K Y does that).
- Saves write `<file>.edit-tmp` then rename over the original. Checked that MSVC's
  `std::filesystem::rename` does replace an existing file.

Testing: `build.cmd test` runs 104 unit checks (buffer, encodings, line endings, undo
grouping, save point). `build.cmd pty` runs `edit.exe` inside a ConPTY, sends key events
in win32-input-mode and mouse as SGR sequences, rebuilds the screen in a small VT emulator,
and checks saved files byte for byte: 42 checks across new file, clipboard, paste burst,
undo/redo, 1252+LF round trip, Borland blocks, dark theme and help, the save prompt, Save
As, mouse and resize. All green, twice in a row. Snapshots in `build\pty\snapshots.html`
looked right (classic blue, grey dialogs, green buttons, drop shadows; dark theme).

The emulator's first version cancelled a pending line wrap on colour changes and drew
every row one cell off. Edit was fine; the raw stream showed it. Fixed in the emulator.

Not done by hand yet: a session in a real Windows Terminal window. Left on the TODO for
Matthew.

## 2026-11-29: M2, the Borland desktop

Matthew said "Start M2" without having tried M1 by hand yet (still on the TODO, and now
covers M2 too).

Built to the plan:
- `app/desktop.cpp`: the windows, back to front. Numbers 1-9 (lowest free), F6 rotates the
  front window to the back so repeated F6 visits every window, Shift+F6 the reverse, Alt+n.
  Mouse: title drag moves, the bottom-right corner resizes, double-click or [↑] zooms, [■]
  closes; the frame goes thin and green while dragging, as in Turbo Vision. Ctrl+F5 does the
  same from the keyboard (Esc puts it back). A text-selection drag keeps the mouse until the
  button comes up, wherever it goes.
- `tv/layout.cpp`: Tile, Cascade, and fitting windows to a resized terminal, as pure
  functions with unit tests. Tile scores each column count by how close the tiles come to
  3:1 in cells; two windows go side by side at 80x23, stacked on a square terminal.
- `tv/menu.cpp`: the menu bar and drop-downs. F10 highlights the bar, Alt+letter or a click
  drops a menu; Left/Right switch, letters choose, press-drag-release works, a click
  elsewhere closes. Keys the menu doesn't use (Alt+X, F1, Ctrl+S) close it and go to the
  app. Items are greyed when they can't apply (Undo with nothing to undo, Paste with no
  text on the clipboard, Find/Replace until M3).
- `tv/dialog.cpp`: dialogs from controls (Label, InputField, Button, CheckBoxes,
  RadioButtons, ListBox, StaticText), with Tab order, Alt+letter hot keys (plain letters too
  when the focus isn't in a text field), a default button, and mouse capture for drags.
- `tv/file_dialog.cpp`: Open and Save As. Folders first, then files matching the pattern,
  then the drives. Moving in the list fills the name field (as TV did). Enter on a folder
  goes in; going up lands on the folder you came from. A pattern, folder or relative path
  typed in the name field works; paths are tidied and long ones shortened from the left.
  Directory listing is in the platform layer (FindFirstFileExW; hidden/system skipped).
- The status line follows context: hints that differ with and without windows, the
  highlighted menu item's description, each dialog's or control's own keys, the size/move
  keys.
- Options → Colors (radio buttons) switches the theme live; Options → Editor sets tab size,
  tab characters and auto indent for every window. Not saved between runs yet (M3).
- Close and Exit prompts per window. Exit goes front to back and closes nothing until every
  answer is in, so Cancel leaves everything as it was.

Smaller decisions are in PLAN.md ("Choices made in M2"): Ctrl+W/Ctrl+F4 close, F3 stays
Open, new windows step in one cell, an untouched NONAME gives way to an opened file.

Testing: unit tests 104 → 135 (wildcards, tile/cascade coverage and overlap for 1-12
windows, resize fitting, drag clamping). End-to-end 42 → 95 checks, five new scenarios:
several windows (F6, Alt+2, Tile, Save all, close with prompt), menus by keyboard and
mouse plus the window list, the file dialog (filter, into a folder, open from the list,
relative path), Options (theme recolours the screen, tab size changes what Tab inserts)
with exit prompts across two files, and mouse window handling (resize, move, double-click
zoom, zoom box, Ctrl+F5, close box, Ctrl+W to an empty desktop). All green twice. The
clipboard scenario skipped itself both runs because the clipboard held rich content; the
paste code didn't change, only its routing to the active window. Snapshots checked in the
browser pane: menus, file dialog, Options dialogs and tiled windows all look like TV.

About 6,760 source lines now (+2,400) and 1,370 of tests. Clean at /W4.

## 2026-11-29: M3 part 1: search, syntax colouring, edit.ini

Matthew: "start M3; we will test fully a little later", and keep a test log open that
never drops an item unless tests are merged. Started TESTLOG.md (everything untested by
hand, M1 onwards, with a 2-minute "Do now" key check at the top, because Windows Terminal
grabbing a key would move M3's bindings) and saved the rule to memory. Split M3 in two
sessions since it's the biggest milestone (PLAN.md); this is part 1.

Built:
- `editor/search.cpp`: plain search with simple case folding (ASCII, Latin-1, Latin
  Extended-A, Greek, Cyrillic) and regular expressions through std::wregex on each line
  converted to UTF-16, with columns mapped back to code points. Whole words, backward,
  a range for "selected text", empty matches allowed only for Replace. `$1`, `$&`, `\n`,
  `\t` in regex replacements.
- `app/search_cmds.cpp`: Find and Replace dialogs laid out like Turbo Vision's (options,
  direction, scope, origin), Search again (repeats Find or Replace), wrap-round for Find,
  the Yes/No/All/Cancel prompt placed clear of the match, Change all as one undo step
  (EditorView::replaceRanges, back to front).
- `editor/syntax.cpp`: a table-driven lexer for 16 languages; one state byte between
  lines, cached in the Document and invalidated from the first changed line (every
  mutation path, undo and redo included, calls synTouch). Borland C++ 3.1's colours on
  blue; VS Code's in the dark theme. Status line shows the language at 90+ columns.
- Bracket pair highlight and jump (Ctrl+], Ctrl+Q [ ]), bookmarks Ctrl+K/Q 0-9 that follow
  edits like the Borland block marks.
- `util/ini.cpp`, `app/config.cpp`: edit.ini with [editor], [display], [keys], [recent].
  Location: EDIT_INI, else beside edit.exe (portable), else %APPDATA%\Edit. Saved through
  a temp file and rename. Keymap gained key-name parsing ("Ctrl+Shift+F", "Ctrl+K X"),
  command names, and rebind/unbind; bad lines are reported in the status line at start.
- File menu lists the last nine files; Options save themselves; `--config=FILE`.

Safety: the end-to-end driver sets EDIT_INI to its work folder, deletes that edit.ini
before each run unless a scenario carries it over, and checks at the end that
%APPDATA%\Edit\edit.ini and a portable edit.ini beside the exe were never created or
changed. Checked by hand too: %APPDATA%\Edit still doesn't exist.

Testing: unit 135 → 213 checks (search, syntax per language, INI, config round trip and
bad values, key names and rebinding). End-to-end 95 → 135 checks, three new scenarios:
find/search again/replace with prompts/regex change all with one undo; syntax colours
checked by cell colour, the on/off option, bracket highlight and jump, bookmarks
following an inserted line; edit.ini keeping the theme, F3 and Ctrl+K X rebound from a
hand-edited file, a bad line reported, the recent files menu. All green twice. One old
check (the help's last page) was pointed at the help's real last line after the help grew.

Snags: a Python heredoc with single quotes broke the Bash tool's quoting outright ("unexpected
EOF"), on top of the backslash mangling noted in M2; scripts now go in scratchpad files.
`quoted()` as a helper name collided with std::quoted through ADL on u32string.

About 8,670 source lines now (+1,900) and 1,710 of tests. Clean at /W4.

## 2026-11-29: M3 part 2: columns, views, session, recovery, wide characters

A side session started from the M3 part 1 session, to finish M3. All seven pieces were
built; none turned out much bigger than planned, so nothing was skipped.

Built:
- **Wide characters** (`utf::charWidth`, a Unicode 16 table of East Asian Wide/Fullwidth
  and emoji ranges). `ScreenBuffer` marks a wide character's right half with code point 0
  and blanks the other half whenever either is drawn over, so the grid always matches what
  the terminal shows; `text()`/`hotText()` count cells. The console writer starts a run at
  a wide character's left half and skips right halves. The editor's column maths moved
  into `editor/columns.cpp` (tabs and wide characters), used for drawing, the cursor,
  Up/Down and mouse clicks. Frame titles truncate by cells.
- **Column blocks**: Alt+Shift+arrows, Alt+drag, and Ctrl+K N (turns the selection into a
  column, then Shift+arrows grow it). The selection is kept in cells, so it reaches past
  short lines. Copy, Cut, Del, Paste (with a column-shaped internal clipboard; a paste of
  exactly that text, including Windows Terminal's typed-in paste, pastes the column), one
  undo step each. Highlighted as a rectangle.
- **Views sharing a document**: `EditWindow` holds a `shared_ptr<Document>`; `Document`
  reports every insert/erase (undo and redo too) to its views (`DocObserver`), skipping the
  one that made it. Each view moves its cursor, selection, block, bookmarks, drag anchors
  and top line. Window > New view; titles `:1`/`:2`; closing one of several views doesn't
  ask; exit and Save all handle a shared file once.
- **Clipboard window** (Edit > Show clipboard): a read-only "special" document, refreshed
  when `GetClipboardSequenceNumber` changes. Edits, Replace and Save say it's read-only.
- **Last session**: `[session]` in edit.ini (restore flag, terminal size, one `window =
  x,y,w,h,zoomed,line,col,top,file` line per window), written on Alt+X and on a console
  close, restored when Edit starts with no files (scaled with `fitToArea`; a file in two
  windows comes back as two views). Options > Editor gained "Reopen files from last time".
- **Recovery**: the ctrl handler now only signals an event on CTRL_CLOSE_EVENT and waits
  (4.5 s) for the main thread, which gets `EventType::Close` from `poll()` (also inside
  modal loops), writes `<file>.edit-recover` for modified files (unnamed ones beside
  edit.ini), saves the session, restores the console and exits. Opening the file offers
  Recover / Discard / Cancel; unnamed ones come back as NONAME windows by themselves.
- **Drag auto-scroll**: while a selection drag is held outside the text, the main loop
  polls every 50 ms and replays the last mouse position.
- Also: `EDIT_CLIPBOARD=private` gives Edit a clipboard of its own (for the tests), and
  `EDIT_OUT` lets build.cmd build and test another exe name.

Matthew was running `build\edit.exe` (the M3 part 1 build, with notes.txt todo.txt: the
TESTLOG command) the whole time, so the exe couldn't be replaced. I left it alone and built
and tested `build\edit-dev.exe` through the new `EDIT_OUT` instead. His `build\edit.exe` is
still the M3 part 1 build until the next `build.cmd` after he closes it.

Testing: unit 213 → 267 checks (widths, the wide-cell grid, column spans/copy/paste plans,
observers in undo/redo order, recovery round trip in Windows-1252, the session section with
a comma in a path and a bad line, new keys). End-to-end 135 → 204 checks, six new
scenarios: wide characters (cells, the right edge, End, Right, Down), column blocks (keys,
copy/paste shape, one-step undo, Alt+drag + Del, Ctrl+K N + Shift+Down + cut, a terminal
paste burst, the clipboard window updating and refusing edits), two views (titles, live
update when tiled, the other view's cursor and bookmark following, no prompt closing one,
one prompt on exit), auto-scroll (a drag held still below the window reached line 48 of
200 in 1.2 s), session restore (places, zoom, cursor; turning it off), recovery (closing
the pseudo console as a terminal does, both kinds of recovery file, Recover, Ctrl+Z back
to the saved text, Discard, Cancel). The real-clipboard scenario skipped itself again (the
clipboard held rich content); the new clipboard tests use the private clipboard, so they
ran. The three failures on the first run were my own wrong expectations (the scroll bar
sits on that row's edge; seven cells, not eight; a missing settle), not Edit.

Snags: the Bash-heredoc backslash trap again (a config.cpp patch refused to apply, as the
edit helper is meant to; config.h had gone in) and Python string escapes cooking C++ escapes
in a test patch (caught before running; raw strings now). The `cd` trap bit once more: a
`cd build/pty && …` moved the primary directory.

About 9,960 source lines now (+1,290) and 2,230 of tests (+520). Clean at /W4.

## 2026-11-29: on GitHub

Matthew made https://github.com/MatthewCarven/Edit (public, empty) and asked for the README
to be got ready too. Added the remote and pushed master; gh is logged in as him and the
credential manager handled it. Checked first that nothing private goes out: the only local
path in the repo (TESTLOG's run command) is now relative, and his other public repos already
carry the same commit email.

The README is now a front page: what Edit is, two screenshots, features, getting it (build
from source; the exe is self-contained), keys, status, then building and testing. The
screenshots are real: a new end-to-end scene tiles demo.cpp and words.py with the Search menu
open (classic) and with the Find dialog (dark), writes each screen as its own HTML page, and
`tests\readme-shots.ps1` renders them with headless Chrome (a throwaway profile) at 2x.
Cascadia Mono at line-height 1.15: at 1.2 thin dark lines showed between rows. End-to-end
checks 204 → 210, all green; the README renders on GitHub with both images.

Later the same evening: Matthew chose the MIT licence. Added LICENSE (copyright 2026 Matthew
Carven) and a Licence section to the README.

## 2026-11-29: CI and releases

GitHub Actions (`.github/workflows/ci.yml`): on every push to master and every pull request,
windows-latest (Windows Server 2025 with Visual Studio 2026) runs `build.cmd`, `build.cmd
test` and `build.cmd pty`, and keeps edit.exe and the captured test screens as artifacts.
A `v*` tag adds a release job (ubuntu-latest, gh CLI, no third-party actions) that publishes
edit.exe and a zip with LICENSE and README. Actions pinned to their current majors
(checkout v7, upload-artifact v7, download-artifact v8).

First run green in about 3 minutes: 267 unit checks and 216 end-to-end checks. The
real-clipboard scenario, which skips itself on Matthew's laptop because his clipboard
always holds rich content, ran on the runner (an empty clipboard), so CI now covers it:
216 there against 210 locally. ConPTY works on hosted runners as it does here. README has
the CI badge and a note on tagging a release. No release made yet: Matthew's call.

Published v0.4.0 at Matthew's say-so: the tag run built, tested (all green) and released
edit.exe plus edit-v0.4.0-windows-x64.zip; the downloaded exe runs ("Edit 0.4 (M3)"). The
release notes are GitHub's generated changelog link only. README now points at the release.
2026-11-30: replaced the v0.4.0 release notes with a proper summary (highlights, getting started,
SmartScreen, known limits, what's next, SHA-256 of both downloads) at Matthew's go-ahead.
