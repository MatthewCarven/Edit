#include "editor/text_buffer.h"

#include <algorithm>
#include <iterator>

#include "util/utf.h"

const char32_t* encodingName(Encoding e) {
  switch (e) {
    case Encoding::Utf8: return U"UTF-8";
    case Encoding::Utf8Bom: return U"UTF-8 BOM";
    case Encoding::Utf16LE: return U"UTF-16 LE";
    case Encoding::Utf16BE: return U"UTF-16 BE";
    case Encoding::Ansi: return U"Windows-1252";
  }
  return U"?";
}

const char32_t* eolName(Eol e) {
  switch (e) {
    case Eol::CRLF: return U"CRLF";
    case Eol::LF: return U"LF";
    case Eol::CR: return U"CR";
  }
  return U"?";
}

TextBuffer::TextBuffer() : lines_(1) {}

Pos TextBuffer::clamp(Pos p) const {
  if (p.line < 0) return {0, 0};
  if (p.line >= lineCount()) return endPos();
  p.col = std::clamp(p.col, 0, lineLength(p.line));
  return p;
}

Pos TextBuffer::endPos() const {
  const int last = lineCount() - 1;
  return {last, lineLength(last)};
}

Pos TextBuffer::endOf(Pos at, std::u32string_view text) {
  const std::size_t lastNl = text.rfind(U'\n');
  if (lastNl == std::u32string_view::npos) {
    return {at.line, at.col + static_cast<int>(text.size())};
  }
  const int newlines = static_cast<int>(std::count(text.begin(), text.end(), U'\n'));
  return {at.line + newlines, static_cast<int>(text.size() - lastNl - 1)};
}

Pos TextBuffer::insert(Pos at, std::u32string_view s) {
  at = clamp(at);
  std::u32string& first = lines_[at.line];
  const std::size_t nl = s.find(U'\n');
  if (nl == std::u32string_view::npos) {
    first.insert(static_cast<std::size_t>(at.col), s);
    return {at.line, at.col + static_cast<int>(s.size())};
  }

  std::u32string tail = first.substr(static_cast<std::size_t>(at.col));
  first.erase(static_cast<std::size_t>(at.col));
  first.append(s.substr(0, nl));

  std::vector<std::u32string> added;
  std::size_t start = nl + 1;
  for (;;) {
    const std::size_t next = s.find(U'\n', start);
    if (next == std::u32string_view::npos) {
      added.emplace_back(s.substr(start));
      break;
    }
    added.emplace_back(s.substr(start, next - start));
    start = next + 1;
  }
  const Pos end{at.line + static_cast<int>(added.size()), static_cast<int>(added.back().size())};
  added.back() += tail;
  lines_.insert(lines_.begin() + at.line + 1, std::make_move_iterator(added.begin()),
                std::make_move_iterator(added.end()));
  return end;
}

void TextBuffer::erase(Pos a, Pos b) {
  a = clamp(a);
  b = clamp(b);
  if (b < a) std::swap(a, b);
  if (a == b) return;
  if (a.line == b.line) {
    lines_[a.line].erase(static_cast<std::size_t>(a.col), static_cast<std::size_t>(b.col - a.col));
    return;
  }
  lines_[a.line].erase(static_cast<std::size_t>(a.col));
  lines_[a.line] += lines_[b.line].substr(static_cast<std::size_t>(b.col));
  lines_.erase(lines_.begin() + a.line + 1, lines_.begin() + b.line + 1);
}

std::u32string TextBuffer::text(Pos a, Pos b) const {
  a = clamp(a);
  b = clamp(b);
  if (b < a) std::swap(a, b);
  if (a.line == b.line) {
    return lines_[a.line].substr(static_cast<std::size_t>(a.col), static_cast<std::size_t>(b.col - a.col));
  }
  std::u32string out = lines_[a.line].substr(static_cast<std::size_t>(a.col));
  for (int l = a.line + 1; l < b.line; ++l) {
    out += U'\n';
    out += lines_[l];
  }
  out += U'\n';
  out += lines_[b.line].substr(0, static_cast<std::size_t>(b.col));
  return out;
}

std::u32string TextBuffer::allText() const { return text({0, 0}, endPos()); }

void TextBuffer::setText(std::u32string_view s) {
  lines_.clear();
  std::size_t start = 0;
  for (;;) {
    const std::size_t next = s.find(U'\n', start);
    if (next == std::u32string_view::npos) {
      lines_.emplace_back(s.substr(start));
      break;
    }
    lines_.emplace_back(s.substr(start, next - start));
    start = next + 1;
  }
}

namespace {

std::u32string decodeUtf16Bytes(std::string_view b, bool bigEndian) {
  std::u16string units;
  units.reserve(b.size() / 2);
  for (std::size_t i = 0; i + 1 < b.size(); i += 2) {
    const auto lo = static_cast<unsigned char>(b[bigEndian ? i + 1 : i]);
    const auto hi = static_cast<unsigned char>(b[bigEndian ? i : i + 1]);
    units.push_back(static_cast<char16_t>(lo | (hi << 8)));
  }
  std::u32string out = utf::fromUtf16(units.data(), units.size());
  if (b.size() % 2) out.push_back(0xFFFD);  // stray last byte
  return out;
}

}  // namespace

DecodedText decodeText(std::string_view b) {
  DecodedText r;
  std::u32string raw;
  auto byteAt = [&](std::size_t i) { return static_cast<unsigned char>(b[i]); };

  if (b.size() >= 3 && byteAt(0) == 0xEF && byteAt(1) == 0xBB && byteAt(2) == 0xBF) {
    if (utf::decodeUtf8Strict(b.substr(3), raw)) {
      r.encoding = Encoding::Utf8Bom;
    } else {
      raw = utf::fromCp1252(b);
      r.encoding = Encoding::Ansi;
    }
  } else if (b.size() >= 2 && byteAt(0) == 0xFF && byteAt(1) == 0xFE) {
    raw = decodeUtf16Bytes(b.substr(2), false);
    r.encoding = Encoding::Utf16LE;
  } else if (b.size() >= 2 && byteAt(0) == 0xFE && byteAt(1) == 0xFF) {
    raw = decodeUtf16Bytes(b.substr(2), true);
    r.encoding = Encoding::Utf16BE;
  } else if (utf::decodeUtf8Strict(b, raw)) {
    r.encoding = Encoding::Utf8;
  } else {
    raw = utf::fromCp1252(b);
    r.encoding = Encoding::Ansi;
  }

  std::size_t crlf = 0, lf = 0, cr = 0;
  r.text.reserve(raw.size());
  for (std::size_t i = 0; i < raw.size(); ++i) {
    const char32_t c = raw[i];
    if (c == U'\r') {
      if (i + 1 < raw.size() && raw[i + 1] == U'\n') {
        ++crlf;
        ++i;
      } else {
        ++cr;
      }
      r.text.push_back(U'\n');
    } else if (c == U'\n') {
      ++lf;
      r.text.push_back(U'\n');
    } else {
      r.text.push_back(c);
    }
  }
  r.mixedEol = (crlf > 0) + (lf > 0) + (cr > 0) > 1;
  if (crlf > 0 && crlf >= lf && crlf >= cr) {
    r.eol = Eol::CRLF;
  } else if (lf > 0 && lf >= cr) {
    r.eol = Eol::LF;
  } else if (cr > 0) {
    r.eol = Eol::CR;
  } else {
    r.eol = Eol::CRLF;  // no line breaks at all: use the Windows default
  }
  return r;
}

EncodedText encodeText(std::u32string_view text, Encoding enc, Eol eol) {
  const std::u32string_view nl = eol == Eol::CRLF ? U"\r\n" : eol == Eol::LF ? U"\n" : U"\r";
  std::u32string joined;
  joined.reserve(text.size() + text.size() / 16);
  for (char32_t c : text) {
    if (c == U'\n') {
      joined += nl;
    } else {
      joined.push_back(c);
    }
  }

  EncodedText r;
  r.encoding = enc;
  switch (enc) {
    case Encoding::Utf8:
      r.bytes = utf::toUtf8(joined);
      break;
    case Encoding::Utf8Bom:
      r.bytes = "\xEF\xBB\xBF" + utf::toUtf8(joined);
      break;
    case Encoding::Utf16LE:
    case Encoding::Utf16BE: {
      const bool be = enc == Encoding::Utf16BE;
      const std::u16string units = utf::toUtf16(joined);
      r.bytes.reserve(2 + units.size() * 2);
      r.bytes += be ? "\xFE\xFF" : "\xFF\xFE";
      for (char16_t u : units) {
        const char lo = static_cast<char>(u & 0xFF);
        const char hi = static_cast<char>(u >> 8);
        r.bytes.push_back(be ? hi : lo);
        r.bytes.push_back(be ? lo : hi);
      }
      break;
    }
    case Encoding::Ansi:
      if (!utf::toCp1252(joined, r.bytes)) {
        r.bytes = utf::toUtf8(joined);
        r.encoding = Encoding::Utf8;
        r.fellBack = true;
      }
      break;
  }
  return r;
}

bool isWordChar(char32_t c) {
  if ((c >= U'0' && c <= U'9') || (c >= U'A' && c <= U'Z') || (c >= U'a' && c <= U'z') || c == U'_') return true;
  if (c < 0xC0 || c == 0xD7 || c == 0xF7) return false;
  if (c >= 0x2000 && c <= 0x2BFF) return false;  // punctuation, symbols, arrows, box drawing
  if (c >= 0x3000 && c <= 0x303F) return false;  // CJK punctuation
  return true;
}
