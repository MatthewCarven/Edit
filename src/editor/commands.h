#pragma once
// Every action Edit can take. Keys, menus and the status line all produce
// these, so an action exists once and can be bound to anything.

enum class Cmd {
  None,

  // Cursor movement. Holding Shift extends the selection.
  CharLeft,
  CharRight,
  LineUp,
  LineDown,
  WordLeft,
  WordRight,
  LineStart,
  LineEnd,
  PageUp,
  PageDown,
  FileStart,
  FileEnd,
  WindowTop,
  WindowBottom,
  ScrollUp,
  ScrollDown,
  GotoBlockBegin,
  GotoBlockEnd,

  // Editing.
  NewLine,
  Tab,
  BackTab,
  Backspace,
  Delete,
  DelWordLeft,
  DelWordRight,
  DelLine,
  DelToEol,
  ToggleInsert,
  DuplicateLine,
  MoveLineUp,
  MoveLineDown,
  SelectAll,
  ClearSelection,
  Copy,
  Cut,
  Paste,
  Undo,
  Redo,

  // Borland blocks (Ctrl+K).
  BlockBegin,
  BlockEnd,
  BlockHide,
  BlockCopy,
  BlockMove,
  BlockDelete,
  BlockIndent,
  BlockUnindent,
  MarkWord,
  MarkLine,

  // Application.
  GotoLine,
  New,
  Open,
  Save,
  SaveAs,
  Exit,
  Help,

  // Files and windows (M2).
  SaveAll,
  Close,
  CloseAll,
  Zoom,
  NextWindow,
  PrevWindow,
  Tile,
  Cascade,
  SizeMove,
  WindowList,
  Menu,
  OptionsEditor,
  OptionsColors,
  About,
  Find,
  Replace,
  SearchAgain,

  // M3.
  MatchBracket,
  SetMark0, SetMark1, SetMark2, SetMark3, SetMark4, SetMark5, SetMark6, SetMark7, SetMark8, SetMark9,
  GotoMark0, GotoMark1, GotoMark2, GotoMark3, GotoMark4, GotoMark5, GotoMark6, GotoMark7, GotoMark8, GotoMark9,

  // M3 part 2.
  ColumnLeft,    // Alt+Shift+arrows: select a column block
  ColumnRight,
  ColumnUp,
  ColumnDown,
  ColumnToggle,  // Ctrl+K N: the selection becomes a column block, or back
  NewView,       // Window > New view: another window on the same file
  ShowClipboard, // Edit > Show clipboard
};

inline bool isMovement(Cmd c) { return c >= Cmd::CharLeft && c <= Cmd::GotoBlockEnd; }
