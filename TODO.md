# TODO

## Waiting on Matthew
- [ ] **Try Edit in a real Windows Terminal window** (still not done since M1; the tests
      drive it through ConPTY, the same machinery, but not with WT's own keybindings in
      the way). Worth checking by hand:
      - M1: Ctrl+V and Shift+Ins paste from another program, Ctrl+C, the mouse, resizing,
        how the Borland blue looks in your font, Alt+Up/Down (WT binds Alt+arrows to
        moving between panes; it should pass them through when there's only one pane).
      - M2: Alt+F/E/S/W/O/H and F10 for the menus, F5/F6/Alt+F3/Ctrl+F5/Ctrl+W,
        Alt+1...9 and Alt+0, dragging windows by the title and corner, double-clicking a
        title, the file dialog on your own folders and drives.
- [ ] Optional: a GitHub remote (`MatthewCarven/<name>`) if you want this pushed.

## Next
- [ ] M3: power editing: search/replace, column blocks, syntax highlighting, config file
      (so Options settings and the theme are kept), recent files (see PLAN.md)

## Later
- [ ] M4: Turbo C++ mode: compile, message window, run, user screen
- [ ] Wide characters: CJK and emoji take two cells in the terminal, but Edit counts one,
      so the rest of that row draws one cell off. Needs a width table (wcwidth).
- [ ] Recovery file: closing the console window (its X) with unsaved changes loses them.
      Write `<file>.edit-recover` from the close handler, offer it on next open (M3).
- [ ] The clipboard end-to-end test skips itself when the clipboard holds anything but
      plain text (to leave it alone), so it didn't run during M2. Run `build.cmd pty`
      once with plain text (or nothing) on the clipboard.
- [ ] Window list: a Close button, as Turbo C++'s had ("Delete").
- [ ] MessageDialog and InputDialog (M1) predate the control-based Dialog; rebuild them on
      it so every dialog behaves the same (tidy-up, no visible change).
- [ ] File dialog: hidden and system files are never listed; maybe a toggle.
- [ ] Dragging a selection past the window edge scrolls only while the mouse moves; a
      timer could keep it scrolling (M3).
- [ ] Mixed line endings are normalised to the majority on save (Edit says so on open).
      Fine for now; maybe a per-file choice in M3.
- [ ] Linux/ANSI platform backend
