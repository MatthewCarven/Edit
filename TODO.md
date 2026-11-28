# TODO

## Waiting on Matthew
- [ ] **Try M1 in a real Windows Terminal window** (the tests drive it through ConPTY, the
      same machinery, but not with WT's own keybindings in the way). Worth checking by
      hand: Ctrl+V and Shift+Ins paste from another program, Ctrl+C, the mouse, resizing,
      and how the Borland blue looks in your font.
- [ ] Optional: a GitHub remote (`MatthewCarven/<name>`) if you want this pushed.

## Next
- [ ] M2: Borland desktop: windows, menus, dialogs, Options → theme switch (see PLAN.md)

## Later
- [ ] M3: power editing: search/replace, column blocks, syntax highlighting, config
- [ ] M4: Turbo C++ mode: compile, message window, run, user screen
- [ ] Wide characters: CJK and emoji take two cells in the terminal, but Edit counts one,
      so the rest of that row draws one cell off. Needs a width table (wcwidth).
- [ ] Recovery file: closing the console window (its X) with unsaved changes loses them.
      Write `<file>.edit-recover` from the close handler, offer it on next open (M3).
- [ ] Status line should change with context (in a dialog it still shows editor hints) (M2).
- [ ] Dragging a selection past the window edge scrolls only while the mouse moves; a
      timer could keep it scrolling (M3).
- [ ] Mixed line endings are normalised to the majority on save (Edit says so on open).
      Fine for now; maybe a per-file choice in M3.
- [ ] Linux/ANSI platform backend
