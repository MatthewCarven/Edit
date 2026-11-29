#pragma once
// The text itself: a vector of lines, each a UTF-32 string with no line
// terminator. Positions are (line, column) in code points, both 0-based.

#include <compare>
#include <string>
#include <string_view>
#include <vector>

struct Pos {
  int line = 0;
  int col = 0;
  friend auto operator<=>(const Pos&, const Pos&) = default;
};

enum class Encoding { Utf8, Utf8Bom, Utf16LE, Utf16BE, Ansi };
enum class Eol { CRLF, LF, CR };

const char32_t* encodingName(Encoding e);
const char32_t* eolName(Eol e);

class TextBuffer {
 public:
  TextBuffer();

  int lineCount() const { return static_cast<int>(lines_.size()); }
  const std::u32string& line(int i) const { return lines_[i]; }
  int lineLength(int i) const { return static_cast<int>(lines_[i].size()); }

  Pos clamp(Pos p) const;
  Pos endPos() const;

  // Inserts text (which may contain '\n') and returns the position just past it.
  Pos insert(Pos at, std::u32string_view text);
  void erase(Pos a, Pos b);
  std::u32string text(Pos a, Pos b) const;
  std::u32string allText() const;
  void setText(std::u32string_view text);  // splits on '\n'

  // Where `text` would end if inserted at `at`.
  static Pos endOf(Pos at, std::u32string_view text);

 private:
  std::vector<std::u32string> lines_;
};

// A file's bytes turned into text with '\n' line breaks, plus what it takes to
// write it back the same way.
struct DecodedText {
  std::u32string text;
  Encoding encoding = Encoding::Utf8;
  Eol eol = Eol::CRLF;
  bool mixedEol = false;  // more than one kind of line ending was found
};
DecodedText decodeText(std::string_view bytes);

struct EncodedText {
  std::string bytes;
  Encoding encoding = Encoding::Utf8;  // what was actually written
  bool fellBack = false;               // asked for Ansi, but the text needed UTF-8
};
EncodedText encodeText(std::u32string_view text, Encoding enc, Eol eol);

// Letters, digits and '_' (and letters beyond Latin-1): what Ctrl+Left/Right,
// double-click and "whole words only" treat as part of a word.
bool isWordChar(char32_t c);
