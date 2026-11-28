#pragma once
// Key bindings: both the modern scheme (Ctrl+C/X/V/Z, Shift+arrows) and
// Borland's (Ctrl+Ins/Shift+Ins/Shift+Del, Ctrl+K and Ctrl+Q chords).

#include <cstdint>
#include <unordered_map>

#include "editor/commands.h"
#include "tv/event.h"

enum class Prefix { None, CtrlK, CtrlQ };

class Keymap {
 public:
  Keymap();

  // Is this key the start of a two-key chord?
  bool isPrefix(const tv::KeyEvent& k, Prefix& p) const;

  // `extend` comes back true when Shift turned a movement into a selection.
  Cmd lookup(const tv::KeyEvent& k, Prefix prefix, bool& extend) const;

 private:
  using Map = std::unordered_map<std::uint32_t, Cmd>;
  static std::uint32_t key(std::uint16_t code, std::uint8_t mods) { return (std::uint32_t(mods) << 16) | code; }
  void bind(Map& m, std::uint16_t code, std::uint8_t mods, Cmd c) { m[key(code, mods)] = c; }

  Map main_;
  Map ctrlK_;
  Map ctrlQ_;
};
