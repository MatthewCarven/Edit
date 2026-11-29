#pragma once
// Input events, independent of the platform that produced them.

#include <cstdint>
#include <string>

namespace tv {

enum Mod : std::uint8_t { ModNone = 0, ModShift = 1, ModCtrl = 2, ModAlt = 4 };

// Key codes. Letter, digit and punctuation keys use their (uppercase) ASCII
// value; everything else is 0x100 and up.
enum KeyCode : std::uint16_t {
  kNone = 0,
  kEnter = 0x100,
  kTab,
  kBackspace,
  kEscape,
  kUp,
  kDown,
  kLeft,
  kRight,
  kHome,
  kEnd,
  kPgUp,
  kPgDn,
  kInsert,
  kDelete,
  kF1,
  kF2,
  kF3,
  kF4,
  kF5,
  kF6,
  kF7,
  kF8,
  kF9,
  kF10,
  kF11,
  kF12,
};

struct KeyEvent {
  std::uint16_t code = kNone;
  std::uint8_t mods = ModNone;
  char32_t ch = 0;  // non-zero: this key types a character (no Ctrl/Alt held)
};

// The key's letter or digit, uppercased, with or without Alt; 0 for anything
// else (and for anything with Ctrl). Used for hot keys: "~F~ile" answers F
// and Alt+F.
inline char32_t letterOf(const KeyEvent& k) {
  if (k.mods & ModCtrl) return 0;
  if (k.ch) return (k.ch >= U'a' && k.ch <= U'z') ? k.ch - 32 : k.ch;
  if ((k.mods & ModAlt) && ((k.code >= 'A' && k.code <= 'Z') || (k.code >= '0' && k.code <= '9'))) return k.code;
  return 0;
}

enum class MouseKind { Down, Up, Move, Wheel };

struct MouseEvent {
  MouseKind kind = MouseKind::Move;
  int x = 0;
  int y = 0;
  std::uint8_t button = 0;   // for Down/Up: 1 left, 2 right, 4 middle
  std::uint8_t buttons = 0;  // buttons held after this event
  int clicks = 1;            // 2 for a double click, 3 for a triple
  int wheel = 0;             // -1 up, +1 down
  std::uint8_t mods = ModNone;
};

// Close: the console window is closing (its X, or the terminal tab). The
// app has a few seconds to save what it must; see plat::Console.
enum class EventType { None, Key, Mouse, Paste, Resize, Close };

struct Event {
  EventType type = EventType::None;
  KeyEvent key;
  MouseEvent mouse;
  std::u32string text;  // Paste
};

}  // namespace tv
