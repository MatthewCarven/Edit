#pragma once
// Finding text: plain or regular expression, with match case, whole words,
// and either direction, inside a range of the buffer. Matches don't span
// lines (a regular expression is tried against one line at a time).

#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "editor/text_buffer.h"

struct SearchOptions {
  bool matchCase = false;
  bool wholeWords = false;
  bool regex = false;
};

struct SearchMatch {
  Pos a, b;                            // the match is [a, b)
  std::vector<std::u32string> groups;  // regex captures; [0] is the whole match
  bool empty() const { return a == b; }
};

class Searcher {
 public:
  Searcher();
  ~Searcher();
  Searcher(const Searcher&) = delete;
  Searcher& operator=(const Searcher&) = delete;

  // False, with a message, if the regular expression doesn't compile.
  bool set(std::u32string_view pattern, const SearchOptions& o, std::u32string& error);
  bool ready() const;
  const std::u32string& pattern() const;
  const SearchOptions& options() const;

  // Forward: the first match starting at or after `from`. Backward: the last
  // match ending at or before `from`. Only matches inside [lo, hi) count.
  // Empty matches (a regex like ^ or x*) are skipped unless allowEmpty.
  bool find(const TextBuffer& b, Pos from, Pos lo, Pos hi, bool backward, SearchMatch& m,
            bool allowEmpty = false) const;

  // What a match is replaced with. For a regular expression, $1..$9 are the
  // groups, $& the whole match, $$ a dollar, \n a line break, \t a tab and
  // \\ a backslash. Plain searches use `with` as it is.
  std::u32string expand(const SearchMatch& m, std::u32string_view with) const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
