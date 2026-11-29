# TODO

## Waiting on Matthew
- [ ] **Work through [TESTLOG.md](TESTLOG.md)**: everything not yet tried by hand, M1 onwards.
      Its "Do now" section (2 minutes) decides whether any keys need to move.
- [ ] Choose a licence for the GitHub repo (none yet, so others may look but not reuse).

## Next
- [ ] M4: Turbo C++ mode: compile, message window, run, user screen

## Later
- [ ] Window list: a Close button, as Turbo C++'s had ("Delete").
- [ ] MessageDialog and InputDialog (M1) predate the control-based Dialog; rebuild them on
      it so every dialog behaves the same (tidy-up, no visible change).
- [ ] File dialog: hidden and system files are never listed; maybe a toggle.
- [ ] Find: a history of recent search strings (Turbo Vision had one, a ↓ beside the field).
- [ ] Syntax: brackets inside strings and comments still count for bracket matching.
- [ ] edit.ini comments the user writes are lost when Edit rewrites the file (only [keys]
      lines are kept). Fine for now; a smarter writer could keep them.
- [ ] Options > Keys: a dialog to rebind keys instead of editing edit.ini.
- [ ] Mixed line endings are normalised to the majority on save (Edit says so on open).
      Fine for now; maybe a per-file choice.
- [ ] Linux/ANSI platform backend
- [ ] Wide characters, the rest (found in M3 part 2): combining accents (e + U+0301), emoji
      sequences (ZWJ families, skin tones, flags) and variation selectors still count one
      cell per code point, so a line holding them draws a cell or two off from there on.
      Needs grapheme clusters, not just a width table.
- [ ] Dialog input fields (Find, Go to line, file names) count code points, not cells: CJK
      typed there puts the field's cursor off. The editor itself is right.
- [ ] Column blocks: tabs inside a column are copied as tabs, so a column pasted at another
      tab alignment can change width. Maybe expand tabs in column copies.
- [ ] Column blocks: Undo brings back the text but not the column selection, and the
      Borland block commands (Ctrl+K C / V / Y) stay line-to-line; column versions of them
      could follow Ctrl+K N.
- [ ] Session: untitled windows aren't kept on Alt+X (Exit has asked about them). A console
      close does keep their text (recovery), so the two could match.
- [ ] Recovery doesn't cover logoff or shutdown: Windows doesn't send those events to
      console programs that use user32 (the clipboard needs it). A hidden window listening
      for WM_QUERYENDSESSION could.
