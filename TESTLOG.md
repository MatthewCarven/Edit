# TESTLOG: things to try by hand

Everything Edit can do that hasn't been tried by a person in a real Windows Terminal
window yet. The automated tests (`build.cmd all`) drive Edit through ConPTY, the same
machinery, but they can't see Windows Terminal's own key bindings, your font, or how it
feels to use.

**Rules (Matthew, 2026-11-29):** keep this log open. Nothing is dropped until it has been
tried, unless several items are merged into one combined test. Matthew tests in batches;
Claude adds every new feature here as it lands and nags about anything still untested.

Mark items `[x]` with the date and any notes when tried. Problems found go to TODO.md.

Run it with:

```
& "C:\Users\Admin\Desktop\-=Programming=-\CEdit Tui\build\edit.exe" notes.txt todo.txt
```

## Do now (2 minutes, it decides key choices for M3)

Windows Terminal claims some keys for itself. If it takes any of these, Edit never sees
them and the binding has to move. Press each one in Edit and note any that do nothing or
do something to the terminal instead:

- [ ] Alt+F (File menu opens), Alt+W, F10
- [ ] Alt+F3 and Ctrl+W (close the window; say No if it asks to save)
- [ ] Alt+1, Alt+2 (switch windows), Alt+0 (window list)
- [ ] F5, F6, Ctrl+F5
- [ ] Alt+Up / Alt+Down (move a line; WT binds Alt+arrows to pane focus)
- [ ] Ctrl+F, Ctrl+H, Ctrl+L, Ctrl+] (M3 will use these: nothing should happen yet)

## M1: the editor core

- [ ] Typing, Enter keeps the indent, Tab / Shift+Tab, Backspace removes an indent level
- [ ] Ctrl+C / Ctrl+X / Ctrl+V with another program (Notepad): both directions
- [ ] Shift+Ins and Ctrl+Ins / Shift+Del (the Borland clipboard keys)
- [ ] Paste a big block from another program with Ctrl+V: one Ctrl+Z removes all of it
- [ ] Undo / redo: Ctrl+Z undoes a word at a time; Ctrl+Y redoes
- [ ] Ctrl+K B, move, Ctrl+K K marks a block; Ctrl+K C copies it, Ctrl+K V moves it
- [ ] Mouse: click, drag-select, double-click a word, triple-click a line, wheel
- [ ] Resize the terminal window: Edit redraws to fit
- [ ] Open a non-UTF-8 file (an old Windows-1252 text file): accents look right; save keeps it 1252
- [ ] Insert key: cursor changes shape (underline / block)
- [ ] How the Borland blue and the dark theme (`--theme=dark`) look in your font
- [ ] Ctrl+Break and closing the terminal tab leave the terminal clean (no stray colours)
- [ ] The automated clipboard test skipped itself in M2 (your clipboard held rich text).
      Copy some plain text, then run `build.cmd pty` once.

## M2: the desktop

- [ ] Open several files: `edit.exe a.txt b.txt c.txt`; each gets a numbered window
- [ ] F6 / Shift+F6 cycle through all windows; Alt+number jumps; Alt+0 lists them
- [ ] Drag a window by its title; resize by its bottom-right corner; double-click the title to zoom
- [ ] Click [■] to close, [↑] to zoom; Ctrl+F5 then arrows / Shift+arrows, Enter
- [ ] Window menu: Tile and Cascade with 2, 3 and 5 windows
- [ ] Menus with the mouse: click a title, click an item; press-drag-release onto an item
- [ ] Greyed items: Edit > Undo greyed in a fresh file; Paste greyed with an empty clipboard
- [ ] File > Open dialog on your own folders: go into folders, up with ..\, change drive,
      type *.txt to filter, type a full path
- [ ] File > Save as to a new name; to an existing file (asks to overwrite)
- [ ] Opening a file that's already open brings its window forward
- [ ] Close a modified window: Yes saves, No discards, Cancel keeps it
- [ ] Alt+X with two modified files: asks about each; Cancel stays with nothing closed
- [ ] Options > Colors switches theme live; Options > Editor tab size changes Tab
- [ ] Close every window: bare desktop, status line shows Ctrl+N New; Ctrl+N works
- [ ] The status line changes in menus (item descriptions) and dialogs (their keys)

## M3: power editing

(Added as features land.)
