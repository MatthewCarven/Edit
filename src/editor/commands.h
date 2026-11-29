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
  Find,         // M3
  Replace,      // M3
  SearchAgain,  // M3
};

inline bool isMovement(Cmd c) { return c >= Cmd::CharLeft && c <= Cmd::GotoBlockEnd; }
