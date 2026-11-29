#include "app/keymap.h"

#include <utility>

using namespace tv;

namespace {

struct NamedCmd {
  Cmd cmd;
  const char32_t* name;
};

// Every command but the bookmarks, whose names are made up below.
constexpr NamedCmd kCmdNames[] = {
    {Cmd::CharLeft, U"CharLeft"}, {Cmd::CharRight, U"CharRight"}, {Cmd::LineUp, U"LineUp"},
    {Cmd::LineDown, U"LineDown"}, {Cmd::WordLeft, U"WordLeft"}, {Cmd::WordRight, U"WordRight"},
    {Cmd::LineStart, U"LineStart"}, {Cmd::LineEnd, U"LineEnd"}, {Cmd::PageUp, U"PageUp"},
    {Cmd::PageDown, U"PageDown"}, {Cmd::FileStart, U"FileStart"}, {Cmd::FileEnd, U"FileEnd"},
    {Cmd::WindowTop, U"WindowTop"}, {Cmd::WindowBottom, U"WindowBottom"}, {Cmd::ScrollUp, U"ScrollUp"},
    {Cmd::ScrollDown, U"ScrollDown"}, {Cmd::GotoBlockBegin, U"GotoBlockBegin"},
    {Cmd::GotoBlockEnd, U"GotoBlockEnd"}, {Cmd::NewLine, U"NewLine"}, {Cmd::Tab, U"Tab"},
    {Cmd::BackTab, U"BackTab"}, {Cmd::Backspace, U"Backspace"}, {Cmd::Delete, U"Delete"},
    {Cmd::DelWordLeft, U"DelWordLeft"}, {Cmd::DelWordRight, U"DelWordRight"}, {Cmd::DelLine, U"DelLine"},
    {Cmd::DelToEol, U"DelToEol"}, {Cmd::ToggleInsert, U"ToggleInsert"}, {Cmd::DuplicateLine, U"DuplicateLine"},
    {Cmd::MoveLineUp, U"MoveLineUp"}, {Cmd::MoveLineDown, U"MoveLineDown"}, {Cmd::SelectAll, U"SelectAll"},
    {Cmd::ClearSelection, U"ClearSelection"}, {Cmd::Copy, U"Copy"}, {Cmd::Cut, U"Cut"}, {Cmd::Paste, U"Paste"},
    {Cmd::Undo, U"Undo"}, {Cmd::Redo, U"Redo"}, {Cmd::BlockBegin, U"BlockBegin"}, {Cmd::BlockEnd, U"BlockEnd"},
    {Cmd::BlockHide, U"BlockHide"}, {Cmd::BlockCopy, U"BlockCopy"}, {Cmd::BlockMove, U"BlockMove"},
    {Cmd::BlockDelete, U"BlockDelete"}, {Cmd::BlockIndent, U"BlockIndent"}, {Cmd::BlockUnindent, U"BlockUnindent"},
    {Cmd::MarkWord, U"MarkWord"}, {Cmd::MarkLine, U"MarkLine"}, {Cmd::GotoLine, U"GotoLine"}, {Cmd::New, U"New"},
    {Cmd::Open, U"Open"}, {Cmd::Save, U"Save"}, {Cmd::SaveAs, U"SaveAs"}, {Cmd::Exit, U"Exit"},
    {Cmd::Help, U"Help"}, {Cmd::SaveAll, U"SaveAll"}, {Cmd::Close, U"Close"}, {Cmd::CloseAll, U"CloseAll"},
    {Cmd::Zoom, U"Zoom"}, {Cmd::NextWindow, U"NextWindow"}, {Cmd::PrevWindow, U"PrevWindow"},
    {Cmd::Tile, U"Tile"}, {Cmd::Cascade, U"Cascade"}, {Cmd::SizeMove, U"SizeMove"},
    {Cmd::WindowList, U"WindowList"}, {Cmd::Menu, U"Menu"}, {Cmd::OptionsEditor, U"OptionsEditor"},
    {Cmd::OptionsColors, U"OptionsColors"}, {Cmd::About, U"About"}, {Cmd::Find, U"Find"},
    {Cmd::Replace, U"Replace"}, {Cmd::SearchAgain, U"SearchAgain"}, {Cmd::MatchBracket, U"MatchBracket"},
    {Cmd::ColumnLeft, U"ColumnLeft"}, {Cmd::ColumnRight, U"ColumnRight"}, {Cmd::ColumnUp, U"ColumnUp"},
    {Cmd::ColumnDown, U"ColumnDown"}, {Cmd::ColumnToggle, U"ColumnToggle"}, {Cmd::NewView, U"NewView"},
    {Cmd::ShowClipboard, U"ShowClipboard"},
};

bool same(std::u32string_view a, std::u32string_view b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    char32_t x = a[i], y = b[i];
    if (x >= U'A' && x <= U'Z') x += 32;
    if (y >= U'A' && y <= U'Z') y += 32;
    if (x != y) return false;
  }
  return true;
}

std::u32string_view trimmed(std::u32string_view s) {
  while (!s.empty() && s.front() == U' ') s.remove_prefix(1);
  while (!s.empty() && s.back() == U' ') s.remove_suffix(1);
  return s;
}

}  // namespace

std::u32string cmdName(Cmd c) {
  for (const NamedCmd& n : kCmdNames) {
    if (n.cmd == c) return n.name;
  }
  const int i = static_cast<int>(c);
  if (c >= Cmd::SetMark0 && c <= Cmd::SetMark9) {
    return U"SetMark" + std::u32string(1, static_cast<char32_t>(U'0' + i - static_cast<int>(Cmd::SetMark0)));
  }
  if (c >= Cmd::GotoMark0 && c <= Cmd::GotoMark9) {
    return U"GotoMark" + std::u32string(1, static_cast<char32_t>(U'0' + i - static_cast<int>(Cmd::GotoMark0)));
  }
  return {};
}

Cmd cmdFromName(std::u32string_view s) {
  s = trimmed(s);
  for (const NamedCmd& n : kCmdNames) {
    if (same(s, n.name)) return n.cmd;
  }
  for (int i = 0; i < 10; ++i) {
    if (same(s, cmdName(static_cast<Cmd>(static_cast<int>(Cmd::SetMark0) + i)))) {
      return static_cast<Cmd>(static_cast<int>(Cmd::SetMark0) + i);
    }
    if (same(s, cmdName(static_cast<Cmd>(static_cast<int>(Cmd::GotoMark0) + i)))) {
      return static_cast<Cmd>(static_cast<int>(Cmd::GotoMark0) + i);
    }
  }
  return Cmd::None;
}

std::vector<std::u32string> allCmdNames() {
  std::vector<std::u32string> out;
  for (const NamedCmd& n : kCmdNames) out.push_back(n.name);
  out.push_back(U"SetMark0..9");
  out.push_back(U"GotoMark0..9");
  return out;
}

bool parseKeyName(std::u32string_view s, std::uint16_t& code, std::uint8_t& mods, std::u32string& error) {
  s = trimmed(s);
  code = 0;
  mods = ModNone;
  // Split on '+', but a trailing "+" alone is the plus key ("Ctrl++").
  std::vector<std::u32string_view> parts;
  std::size_t start = 0;
  while (start < s.size()) {
    std::size_t plus = s.find(U'+', start);
    if (plus == start) plus = s.find(U'+', start + 1);  // "+" as the key itself
    if (plus == std::u32string_view::npos) plus = s.size();
    parts.push_back(trimmed(s.substr(start, plus - start)));
    start = plus + 1;
  }
  if (parts.empty()) {
    error = U"no key given";
    return false;
  }
  for (std::size_t i = 0; i + 1 < parts.size(); ++i) {
    if (same(parts[i], U"ctrl") || same(parts[i], U"control")) {
      mods |= ModCtrl;
    } else if (same(parts[i], U"shift")) {
      mods |= ModShift;
    } else if (same(parts[i], U"alt")) {
      mods |= ModAlt;
    } else {
      error = U"\"" + std::u32string(parts[i]) + U"\" isn't Ctrl, Shift or Alt";
      return false;
    }
  }
  const std::u32string_view k = parts.back();
  static const std::pair<const char32_t*, std::uint16_t> named[] = {
      {U"enter", kEnter}, {U"return", kEnter}, {U"tab", kTab}, {U"backspace", kBackspace}, {U"bksp", kBackspace},
      {U"esc", kEscape}, {U"escape", kEscape}, {U"up", kUp}, {U"down", kDown}, {U"left", kLeft},
      {U"right", kRight}, {U"home", kHome}, {U"end", kEnd}, {U"pgup", kPgUp}, {U"pageup", kPgUp},
      {U"pgdn", kPgDn}, {U"pagedown", kPgDn}, {U"ins", kInsert}, {U"insert", kInsert}, {U"del", kDelete},
      {U"delete", kDelete}, {U"space", ' '},
  };
  for (const auto& [name, c] : named) {
    if (same(k, name)) code = c;
  }
  if (!code && k.size() >= 2 && (k[0] == U'F' || k[0] == U'f')) {
    int n = 0;
    for (std::size_t i = 1; i < k.size() && n < 100; ++i) {
      if (k[i] < U'0' || k[i] > U'9') {
        n = 0;
        break;
      }
      n = n * 10 + static_cast<int>(k[i] - U'0');
    }
    if (n >= 1 && n <= 12) code = static_cast<std::uint16_t>(kF1 + n - 1);
  }
  if (!code && k.size() == 1 && k[0] > U' ' && k[0] < 0x7F) {
    code = static_cast<std::uint16_t>((k[0] >= U'a' && k[0] <= U'z') ? k[0] - 32 : k[0]);
  }
  if (!code) {
    error = U"\"" + std::u32string(k) + U"\" isn't a key name";
    return false;
  }
  return true;
}

bool Keymap::rebind(std::u32string_view keyName, std::u32string_view command, std::u32string& error) {
  keyName = trimmed(keyName);
  const bool unbind = same(trimmed(command), U"none");
  const Cmd c = cmdFromName(command);
  if (!unbind && c == Cmd::None) {
    error = U"\"" + std::u32string(trimmed(command)) + U"\" isn't a command";
    return false;
  }
  // "Ctrl+K X": a Borland two-key chord.
  Map* map = &main_;
  std::u32string_view second;
  const std::size_t space = keyName.find(U' ');
  if (space != std::u32string_view::npos) {
    second = trimmed(keyName.substr(space + 1));
    keyName = keyName.substr(0, space);
  }
  std::uint16_t code = 0;
  std::uint8_t mods = 0;
  if (!parseKeyName(keyName, code, mods, error)) return false;
  const bool isChordStart = mods == ModCtrl && (code == 'K' || code == 'Q');
  if (!second.empty()) {
    if (!isChordStart) {
      error = U"two-key commands start with Ctrl+K or Ctrl+Q";
      return false;
    }
    map = code == 'K' ? &ctrlK_ : &ctrlQ_;
    std::uint8_t ignored = 0;
    if (!parseKeyName(second, code, ignored, error)) return false;
    mods = ModNone;
  } else if (isChordStart) {
    error = U"Ctrl+K and Ctrl+Q start Borland's two-key commands and can't be rebound";
    return false;
  }
  if (unbind) {
    map->erase(key(code, mods));
  } else {
    bind(*map, code, mods, c);
  }
  return true;
}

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

  // Column blocks: Alt+Shift+arrows (and Alt+drag, and Ctrl+K N below).
  bind(main_, kLeft, A | S, Cmd::ColumnLeft);
  bind(main_, kRight, A | S, Cmd::ColumnRight);
  bind(main_, kUp, A | S, Cmd::ColumnUp);
  bind(main_, kDown, A | S, Cmd::ColumnDown);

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
  bind(ctrlK_, 'N', N, Cmd::ColumnToggle);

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
