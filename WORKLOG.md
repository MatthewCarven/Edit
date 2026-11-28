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
