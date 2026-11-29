#include "app/keymap.h"

using namespace tv;

Keymap::Keymap() {
  constexpr std::uint8_t N = ModNone, S = ModShift, C = ModCtrl, A = ModAlt;

  // Movement (Shift+any of these selects).
  bind(main_, kLeft, N, Cmd::CharLeft);
  bind(main_, kRight, N, Cmd::CharRight);
  bind(main_, kUp, N, Cmd::LineUp);
  bind(main_, kDown, N, Cmd::LineDown);
  bind(main_, kHome, N, Cmd::LineStart);
  bind(main_, kEnd, N, Cmd::LineEnd);
  bind(main_, kPgUp, N, Cmd::PageUp);
  bind(main_, kPgDn, N, Cmd::PageDown);
  bind(main_, kLeft, C, Cmd::WordLeft);
  bind(main_, kRight, C, Cmd::WordRight);
  bind(main_, kHome, C, Cmd::FileStart);
  bind(main_, kEnd, C, Cmd::FileEnd);
  bind(main_, kPgUp, C, Cmd::WindowTop);
  bind(main_, kPgDn, C, Cmd::WindowBottom);
  bind(main_, kUp, C, Cmd::ScrollUp);
  bind(main_, kDown, C, Cmd::ScrollDown);
  bind(main_, kUp, A, Cmd::MoveLineUp);
  bind(main_, kDown, A, Cmd::MoveLineDown);

  // Editing.
  bind(main_, kEnter, N, Cmd::NewLine);
  bind(main_, kTab, N, Cmd::Tab);
  bind(main_, kTab, S, Cmd::BackTab);
  bind(main_, kBackspace, N, Cmd::Backspace);
  bind(main_, kBackspace, S, Cmd::Backspace);
  bind(main_, kDelete, N, Cmd::Delete);
  bind(main_, kBackspace, C, Cmd::DelWordLeft);
  bind(main_, kDelete, C, Cmd::DelWordRight);
  bind(main_, 'T', C, Cmd::DelWordRight);  // WordStar
  bind(main_, 'Y', C | S, Cmd::DelLine);
  bind(main_, 'D', C, Cmd::DuplicateLine);
  bind(main_, kInsert, N, Cmd::ToggleInsert);
  bind(main_, kEscape, N, Cmd::ClearSelection);

  // Clipboard and undo: modern and Borland side by side.
  bind(main_, 'A', C, Cmd::SelectAll);
  bind(main_, 'C', C, Cmd::Copy);
  bind(main_, kInsert, C, Cmd::Copy);
  bind(main_, 'X', C, Cmd::Cut);
  bind(main_, kDelete, S, Cmd::Cut);
  bind(main_, 'V', C, Cmd::Paste);
  bind(main_, kInsert, S, Cmd::Paste);
  bind(main_, 'Z', C, Cmd::Undo);
  bind(main_, kBackspace, A, Cmd::Undo);
  bind(main_, 'Y', C, Cmd::Redo);
  bind(main_, 'Z', C | S, Cmd::Redo);
  bind(main_, kBackspace, A | S, Cmd::Redo);

  // Files and the rest.
  bind(main_, 'G', C, Cmd::GotoLine);
  bind(main_, 'N', C, Cmd::New);
  bind(main_, 'O', C, Cmd::Open);
  bind(main_, kF3, N, Cmd::Open);
  bind(main_, 'S', C, Cmd::Save);
  bind(main_, kF2, N, Cmd::Save);
  bind(main_, 'S', C | S, Cmd::SaveAs);
  bind(main_, kF12, N, Cmd::SaveAs);
  bind(main_, 'X', A, Cmd::Exit);
  bind(main_, kF1, N, Cmd::Help);

  // Windows, as in Turbo C++, plus the usual Ctrl+W / Ctrl+F4 to close.
  bind(main_, kF5, N, Cmd::Zoom);
  bind(main_, kF6, N, Cmd::NextWindow);
  bind(main_, kF6, S, Cmd::PrevWindow);
  bind(main_, kF5, C, Cmd::SizeMove);
  bind(main_, kF3, A, Cmd::Close);
  bind(main_, kF4, C, Cmd::Close);
  bind(main_, 'W', C, Cmd::Close);
  bind(main_, '0', A, Cmd::WindowList);
  bind(main_, kF10, N, Cmd::Menu);

  // Search: modern keys, and Borland's Ctrl+Q F / Ctrl+Q A / Ctrl+L.
  bind(main_, 'F', C, Cmd::Find);
  bind(main_, 'H', C, Cmd::Replace);
  bind(main_, 'L', C, Cmd::SearchAgain);
  bind(main_, ']', C, Cmd::MatchBracket);

  // Ctrl+K: blocks.
  bind(ctrlK_, 'B', N, Cmd::BlockBegin);
  bind(ctrlK_, 'K', N, Cmd::BlockEnd);
  bind(ctrlK_, 'H', N, Cmd::BlockHide);
  bind(ctrlK_, 'C', N, Cmd::BlockCopy);
  bind(ctrlK_, 'V', N, Cmd::BlockMove);
  bind(ctrlK_, 'Y', N, Cmd::BlockDelete);
  bind(ctrlK_, 'I', N, Cmd::BlockIndent);
  bind(ctrlK_, 'U', N, Cmd::BlockUnindent);
  bind(ctrlK_, 'T', N, Cmd::MarkWord);
  bind(ctrlK_, 'L', N, Cmd::MarkLine);
  bind(ctrlK_, 'S', N, Cmd::Save);

  // Ctrl+Q: quick movement.
  bind(ctrlQ_, 'S', N, Cmd::LineStart);
  bind(ctrlQ_, 'D', N, Cmd::LineEnd);
  bind(ctrlQ_, 'R', N, Cmd::FileStart);
  bind(ctrlQ_, 'C', N, Cmd::FileEnd);
  bind(ctrlQ_, 'E', N, Cmd::WindowTop);
  bind(ctrlQ_, 'X', N, Cmd::WindowBottom);
  bind(ctrlQ_, 'B', N, Cmd::GotoBlockBegin);
  bind(ctrlQ_, 'K', N, Cmd::GotoBlockEnd);
  bind(ctrlQ_, 'Y', N, Cmd::DelToEol);
  bind(ctrlQ_, 'F', N, Cmd::Find);
  bind(ctrlQ_, 'A', N, Cmd::Replace);
  bind(ctrlQ_, '[', N, Cmd::MatchBracket);
  bind(ctrlQ_, ']', N, Cmd::MatchBracket);

  // Bookmarks: Ctrl+K 0-9 sets one, Ctrl+Q 0-9 goes back to it.
  for (int i = 0; i < 10; ++i) {
    bind(ctrlK_, static_cast<std::uint16_t>('0' + i), N, static_cast<Cmd>(static_cast<int>(Cmd::SetMark0) + i));
    bind(ctrlQ_, static_cast<std::uint16_t>('0' + i), N, static_cast<Cmd>(static_cast<int>(Cmd::GotoMark0) + i));
  }
}

bool Keymap::isPrefix(const KeyEvent& k, Prefix& p) const {
  if (k.mods != ModCtrl) return false;
  if (k.code == 'K') {
    p = Prefix::CtrlK;
    return true;
  }
  if (k.code == 'Q') {
    p = Prefix::CtrlQ;
    return true;
  }
  return false;
}

Cmd Keymap::lookup(const KeyEvent& k, Prefix prefix, bool& extend) const {
  extend = false;
  if (prefix != Prefix::None) {
    // The second key of a chord works with or without Ctrl: ^K B = ^K ^B.
    std::uint16_t code = k.code;
    if (code == 0 && k.ch >= U'a' && k.ch <= U'z') code = static_cast<std::uint16_t>(k.ch - 32);
    if (code == 0 && k.ch > U' ' && k.ch < 0x7F) code = static_cast<std::uint16_t>(k.ch);  // digits, [ ]
    const Map& m = prefix == Prefix::CtrlK ? ctrlK_ : ctrlQ_;
    const auto it = m.find(key(code, ModNone));
    return it == m.end() ? Cmd::None : it->second;
  }
  if (auto it = main_.find(key(k.code, k.mods)); it != main_.end()) return it->second;
  if (k.mods & ModShift) {
    if (auto it = main_.find(key(k.code, static_cast<std::uint8_t>(k.mods & ~ModShift))); it != main_.end()) {
      extend = isMovement(it->second);
      // Shift with a typing key is just a capital letter, not a command.
      if (k.ch && !extend) return Cmd::None;
      return it->second;
    }
  }
  return Cmd::None;
}
