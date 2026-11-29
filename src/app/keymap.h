#pragma once
// Key bindings: both the modern scheme (Ctrl+C/X/V/Z, Shift+arrows) and
// Borland's (Ctrl+Ins/Shift+Ins/Shift+Del, Ctrl+K and Ctrl+Q chords).

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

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

  // A binding from the config file: a key ("Ctrl+Shift+F", "F3", "Ctrl+K X")
  // and a command name ("Find"), or "None" to unbind the key. False, with a
  // message, if either isn't understood.
  bool rebind(std::u32string_view keyName, std::u32string_view command, std::u32string& error);

 private:
  using Map = std::unordered_map<std::uint32_t, Cmd>;
  static std::uint32_t key(std::uint16_t code, std::uint8_t mods) { return (std::uint32_t(mods) << 16) | code; }
  void bind(Map& m, std::uint16_t code, std::uint8_t mods, Cmd c) { m[key(code, mods)] = c; }

  Map main_;
  Map ctrlK_;
  Map ctrlQ_;
};

// Command names, as used in the config file's [keys] section.
std::u32string cmdName(Cmd c);           // "Find"; empty for Cmd::None
Cmd cmdFromName(std::u32string_view s);  // Cmd::None if unknown (any case)
std::vector<std::u32string> allCmdNames();

// "Ctrl+Shift+F" -> code and modifiers. False with a message if it isn't a key.
bool parseKeyName(std::u32string_view s, std::uint16_t& code, std::uint8_t& mods, std::u32string& error);
