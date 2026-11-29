#include "editor/search.h"

#include <algorithm>
#include <regex>

#include "util/utf.h"

namespace {

// Simple case folding: ASCII, Latin-1, Latin Extended-A, Greek and Cyrillic.
char32_t fold(char32_t c) {
  if (c < 0x80) return (c >= U'A' && c <= U'Z') ? c + 32 : c;
  if (c >= 0xC0 && c <= 0xDE && c != 0xD7) return c + 32;
  if (c == 0x178) return 0xFF;  // Ÿ
  if (c == 0x138) return c;     // ĸ has no capital
  if (c >= 0x100 && c <= 0x17F) {
    if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) return (c % 2 == 1) ? c + 1 : c;
    return (c % 2 == 0) ? c + 1 : c;
  }
  if (c >= 0x391 && c <= 0x3AB && c != 0x3A2) return c + 32;  // Greek capitals
  if (c >= 0x410 && c <= 0x42F) return c + 32;                // Cyrillic А-Я
  if (c >= 0x400 && c <= 0x40F) return c + 80;                // Cyrillic Ѐ-Џ
  return c;
}

bool wordBoundaryOk(const std::u32string& line, int a, int b) {
  const bool before = a > 0 && isWordChar(line[static_cast<std::size_t>(a - 1)]);
  const bool after = b < static_cast<int>(line.size()) && isWordChar(line[static_cast<std::size_t>(b)]);
  return !before && !after;
}

}  // namespace

struct Searcher::Impl {
  std::u32string pattern;
  std::u32string folded;  // the pattern, case-folded unless matching case
  SearchOptions opt;
  bool ready = false;
  std::wregex re;

  // Every match in one line, in order, as [start, end) code point columns.
  void lineMatches(const std::u32string& line, std::vector<SearchMatch>& out, int lineNo) const {
    out.clear();
    if (!opt.regex) {
      const int n = static_cast<int>(line.size()), m = static_cast<int>(folded.size());
      if (m == 0) return;
      for (int i = 0; i + m <= n; ++i) {
        int k = 0;
        while (k < m) {
          const char32_t c = line[static_cast<std::size_t>(i + k)];
          if ((opt.matchCase ? c : fold(c)) != folded[static_cast<std::size_t>(k)]) break;
          ++k;
        }
        if (k == m) {
          SearchMatch sm;
          sm.a = {lineNo, i};
          sm.b = {lineNo, i + m};
          out.push_back(std::move(sm));
        }
      }
      return;
    }
    // Regular expressions run on UTF-16; map unit offsets back to columns.
    std::wstring w;
    std::vector<int> colOf;  // UTF-16 index -> code point column
    w.reserve(line.size());
    for (std::size_t i = 0; i < line.size(); ++i) {
      const char32_t c = line[i];
      if (c >= 0x10000) {
        const char32_t v = c - 0x10000;
        w.push_back(static_cast<wchar_t>(0xD800 + (v >> 10)));
        w.push_back(static_cast<wchar_t>(0xDC00 + (v & 0x3FF)));
        colOf.push_back(static_cast<int>(i));
        colOf.push_back(static_cast<int>(i));
      } else {
        w.push_back(static_cast<wchar_t>(c));
        colOf.push_back(static_cast<int>(i));
      }
    }
    colOf.push_back(static_cast<int>(line.size()));
    auto it = std::wsregex_iterator(w.begin(), w.end(), re);
    for (; it != std::wsregex_iterator(); ++it) {
      const std::wsmatch& mr = *it;
      SearchMatch sm;
      sm.a = {lineNo, colOf[static_cast<std::size_t>(mr.position(0))]};
      sm.b = {lineNo, colOf[static_cast<std::size_t>(mr.position(0) + mr.length(0))]};
      for (std::size_t g = 0; g < mr.size(); ++g) sm.groups.push_back(utf::fromWide(mr[g].str()));
      out.push_back(std::move(sm));
    }
  }
};

Searcher::Searcher() : impl_(std::make_unique<Impl>()) {}
Searcher::~Searcher() = default;

bool Searcher::ready() const { return impl_->ready; }
const std::u32string& Searcher::pattern() const { return impl_->pattern; }
const SearchOptions& Searcher::options() const { return impl_->opt; }

bool Searcher::set(std::u32string_view pattern, const SearchOptions& o, std::u32string& error) {
  Impl& s = *impl_;
  s.ready = false;
  s.pattern = std::u32string(pattern);
  s.opt = o;
  if (pattern.empty()) {
    error = U"Type something to find";
    return false;
  }
  if (o.regex) {
    try {
      auto flags = std::regex_constants::ECMAScript;
      if (!o.matchCase) flags |= std::regex_constants::icase;
      s.re.assign(utf::toWide(s.pattern), flags);
    } catch (const std::regex_error&) {
      error = U"That isn't a valid regular expression";
      return false;
    }
  } else {
    s.folded = s.pattern;
    if (!o.matchCase) {
      for (char32_t& c : s.folded) c = fold(c);
    }
  }
  s.ready = true;
  return true;
}

bool Searcher::find(const TextBuffer& b, Pos from, Pos lo, Pos hi, bool backward, SearchMatch& m,
                    bool allowEmpty) const {
  const Impl& s = *impl_;
  if (!s.ready) return false;
  lo = b.clamp(lo);
  hi = b.clamp(hi);
  from = b.clamp(from);
  std::vector<SearchMatch> ms;
  auto acceptable = [&](const SearchMatch& sm) {
    if (sm.a < lo || hi < sm.b) return false;
    if (!allowEmpty && sm.empty()) return false;
    if (s.opt.wholeWords && !wordBoundaryOk(b.line(sm.a.line), sm.a.col, sm.b.col)) return false;
    return true;
  };
  try {
    if (!backward) {
      for (int li = std::max(from.line, lo.line); li <= hi.line; ++li) {
        s.lineMatches(b.line(li), ms, li);
        for (const SearchMatch& sm : ms) {
          if (sm.a < from || !acceptable(sm)) continue;
          m = sm;
          return true;
        }
      }
    } else {
      for (int li = std::min(from.line, hi.line); li >= lo.line; --li) {
        s.lineMatches(b.line(li), ms, li);
        for (auto it = ms.rbegin(); it != ms.rend(); ++it) {
          if (from < it->b || !acceptable(*it)) continue;
          m = *it;
          return true;
        }
      }
    }
  } catch (const std::regex_error&) {
    return false;  // too complex for this line (MSVC limits regex recursion)
  }
  return false;
}

std::u32string Searcher::expand(const SearchMatch& m, std::u32string_view with) const {
  if (!impl_->opt.regex) return std::u32string(with);
  std::u32string out;
  for (std::size_t i = 0; i < with.size(); ++i) {
    const char32_t c = with[i];
    const char32_t next = i + 1 < with.size() ? with[i + 1] : 0;
    if (c == U'$' && next == U'$') {
      out += U'$';
      ++i;
    } else if (c == U'$' && next == U'&') {
      if (!m.groups.empty()) out += m.groups[0];
      ++i;
    } else if (c == U'$' && next >= U'0' && next <= U'9') {
      const std::size_t g = static_cast<std::size_t>(next - U'0');
      if (g < m.groups.size()) out += m.groups[g];
      ++i;
    } else if (c == U'\\' && next == U'n') {
      out += U'\n';
      ++i;
    } else if (c == U'\\' && next == U't') {
      out += U'\t';
      ++i;
    } else if (c == U'\\' && next == U'\\') {
      out += U'\\';
      ++i;
    } else {
      out += c;
    }
  }
  return out;
}
