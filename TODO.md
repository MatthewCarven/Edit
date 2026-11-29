# TODO

## Waiting on Matthew
- [ ] **Work through [TESTLOG.md](TESTLOG.md)**: everything not yet tried by hand, M1 onwards.
      Its "Do now" section (2 minutes) decides whether any keys need to move.
- [ ] Optional: a GitHub remote (`MatthewCarven/<name>`) if you want this pushed.

## Next
- [ ] M3 part 2 (next session): column blocks, multiple views of one file, clipboard
      window, restore last session, recovery file on console close, wide characters,
      drag auto-scroll

## Later
- [ ] M4: Turbo C++ mode: compile, message window, run, user screen
- [ ] Wide characters: CJK and emoji take two cells in the terminal, but Edit counts one,
      so the rest of that row draws one cell off. Needs a width table (wcwidth).
- [ ] Recovery file: closing the console window (its X) with unsaved changes loses them.
      Write `<file>.edit-recover` from the close handler, offer it on next open (M3).
- [ ] Window list: a Close button, as Turbo C++'s had ("Delete").
- [ ] MessageDialog and InputDialog (M1) predate the control-based Dialog; rebuild them on
      it so every dialog behaves the same (tidy-up, no visible change).
- [ ] File dialog: hidden and system files are never listed; maybe a toggle.
- [ ] Find: a history of recent search strings (Turbo Vision had one, a ↓ beside the field).
- [ ] Syntax: brackets inside strings and comments still count for bracket matching.
- [ ] edit.ini comments the user writes are lost when Edit rewrites the file (only [keys]
      lines are kept). Fine for now; a smarter writer could keep them.
- [ ] Options > Keys: a dialog to rebind keys instead of editing edit.ini.
- [ ] Dragging a selection past the window edge scrolls only while the mouse moves; a
      timer could keep it scrolling (M3).
- [ ] Mixed line endings are normalised to the majority on save (Edit says so on open).
      Fine for now; maybe a per-file choice in M3.
- [ ] Linux/ANSI platform backend
