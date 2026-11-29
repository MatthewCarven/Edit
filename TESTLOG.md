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
build\edit.exe notes.txt todo.txt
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
- [ ] Alt+Shift+Up/Down/Left/Right (added with M3 part 2: they select a column block; WT
      binds them to resizing panes, which should pass them on when there's only one pane)

## Releases

- [ ] v0.4.0: download edit.exe from https://github.com/MatthewCarven/Edit/releases/tag/v0.4.0
      and run it. Does SmartScreen warn (it isn't code-signed)? Does it start from a
      folder with no edit.ini, and open a file?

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

- [ ] Ctrl+F: find a word; Ctrl+L finds the next; at the end it goes round to the start
- [ ] Find options: Case sensitive, Whole words only, Backward, Entire scope
- [ ] Select several lines, Ctrl+F with "Selected text": only finds inside the selection
- [ ] Regular expression find, e.g. `\d+` or `^#`
- [ ] Ctrl+H Replace with prompts: Yes / No / All / Cancel; the prompt doesn't cover the text
- [ ] Replace > Change all, then one Ctrl+Z undoes all of it
- [ ] Regex replace with groups: find `(\w+)=(\w+)`, replace with `$2=$1`
- [ ] Borland keys: Ctrl+Q F (find), Ctrl+Q A (replace)
- [ ] Syntax colours on your own files: C/C++, C#, Python, JS/TS, JSON, .cmd, .ps1, .md,
      .ini, XML/HTML. Long block comments and Python """ strings colour right after scrolling
- [ ] Options > Editor > Syntax colouring off and on
- [ ] Both themes with syntax colours: are they readable?
- [ ] Bracket matching: cursor next to ( [ { or ) ] }: the pair lights up; Ctrl+] jumps (or Ctrl+Q [)
- [ ] Bookmarks: Ctrl+K 1 sets, move away, Ctrl+Q 1 comes back; they follow inserted lines
- [ ] Options are kept: change the theme and tab size, quit, start again
- [ ] edit.ini is in %APPDATA%\Edit; open it in Edit, add `F3 = SearchAgain` under
      [keys], restart: F3 now finds the next match. A typo there is reported at start
- [ ] File menu lists recently opened files; Alt+F then 1 opens the newest
- [ ] F1 help shows the new Search, bookmark and settings sections

### M3 part 2

- [ ] Column block with Alt+Shift+arrows: a rectangle lights up, past the ends of short lines
- [ ] Column block with Alt+drag; and Ctrl+K N on a Shift+arrow selection, then Shift+Down
- [ ] Ctrl+C a column, paste it elsewhere with Ctrl+V: it goes in as a column. Ctrl+Z undoes it
      in one step
- [ ] Paste a copied column into Notepad: plain lines. Copy something in Notepad, paste in
      Edit: ordinary paste again
- [ ] Del and Ctrl+X on a column; Shift+Ins pastes a column too
- [ ] Window > New view: a second window on the same file, titles :1 and :2. Type in one,
      watch the other; set a bookmark in one and add lines above it in the other
- [ ] Close one of two views of a modified file: no question. Close the last: "Save?"
- [ ] Edit > Show clipboard: a Clipboard window; copy something in another program and see it
      update; typing in it says read-only
- [ ] Quit with a few windows open (one zoomed, cursors somewhere), start `edit.exe` with no
      files: they all come back in place. Options > Editor > Reopen files from last time off:
      they don't
- [ ] **Worth trying soon:** type in a file without saving, plus a new NONAME file, then close
      the Windows Terminal tab with its X. Start Edit again: it offers the changes back
      (Recover / Discard / Cancel) and the NONAME file comes back by itself. Also try closing
      a classic console window (conhost) the same way
- [ ] CJK and emoji in a file (e.g. 中文 and 😀): the cursor lands on them right, the rest of
      the line and the window's right edge stay in place, End and Up/Down keep the column
- [ ] Drag a selection below the window and hold the mouse still: it keeps scrolling
