// Find, Replace and Search again: the dialogs (laid out as Turbo Vision's)
// and the search loops. The searching itself is editor/search.cpp.

#include "app/edit_app.h"
#include "tv/dialog.h"
#include "util/utf.h"

namespace {

std::u32string inQuotes(const std::u32string& s) { return U"\"" + s + U"\""; }

Pos nextChar(const TextBuffer& b, Pos p) {
  if (p.col < b.lineLength(p.line)) return {p.line, p.col + 1};
  if (p.line + 1 < b.lineCount()) return {p.line + 1, 0};
  return p;
}

Pos prevChar(const TextBuffer& b, Pos p) {
  if (p.col > 0) return {p.line, p.col - 1};
  if (p.line > 0) return {p.line - 1, b.lineLength(p.line - 1)};
  return p;
}

// Where `p` ends up after [a, b) is replaced by text ending at `e`.
Pos afterReplace(Pos p, Pos a, Pos b, Pos e) {
  if (p < b) return p < a ? p : a;
  if (p.line == b.line) return {e.line, e.col + (p.col - b.col)};
  return {p.line + (e.line - b.line), p.col};
}

}  // namespace

void EditApp::searchScope(const TextBuffer& b, Pos& lo, Pos& hi) const {
  lo = {0, 0};
  hi = b.endPos();
  if (selectedScope_) {
    lo = b.clamp(scopeLo_);
    hi = b.clamp(scopeHi_);
  }
}

int EditApp::searchDialog(bool replace) {
  EditorView* ed = editor();
  const int y = replace ? 8 : 5;            // the Options / Direction row
  const int y2 = y + (replace ? 6 : 5);     // the Scope / Origin row
  tv::Dialog d(*theme_, replace ? U"Replace Text" : U"Find Text", 58, y2 + 7);

  std::u32string initial = ed->singleLineSelection();
  if (initial.empty()) initial = findText_;
  auto* find = d.add<tv::InputField>(tv::Rect{3, 3, 52, 1}, initial);
  d.add<tv::Label>(tv::Rect{3, 2, 20, 1}, U"~T~ext to find", find);
  find->hint = U" The text to look for   ~Tab~ Next field   ~Enter~ OK   ~Esc~ Cancel";
  tv::InputField* repl = nullptr;
  if (replace) {
    repl = d.add<tv::InputField>(tv::Rect{3, 6, 52, 1}, replaceText_);
    d.add<tv::Label>(tv::Rect{3, 5, 20, 1}, U"~N~ew text", repl);
    repl->hint = U" Replace with this; with a regular expression, $1 is the first group, \\n a line break";
  }

  d.add<tv::StaticText>(tv::Rect{3, y, 20, 1}, U"Options");
  d.add<tv::StaticText>(tv::Rect{31, y, 20, 1}, U"Direction");
  std::vector<std::u32string> items{U"~C~ase sensitive", U"~W~hole words only", U"~R~egular expression"};
  if (replace) items.push_back(U"~P~rompt on replace");
  auto* opts = d.add<tv::CheckBoxes>(tv::Rect{3, y + 1, 26, static_cast<int>(items.size())}, items);
  opts->values = {searchOpt_.matchCase, searchOpt_.wholeWords, searchOpt_.regex};
  if (replace) opts->values.push_back(promptReplace_);
  opts->hint = U" ~Space~ Tick or untick   ~↑↓~ Move   ~Enter~ OK   ~Esc~ Cancel";
  auto* dir = d.add<tv::RadioButtons>(tv::Rect{31, y + 1, 24, 2},
                                      std::vector<std::u32string>{U"~F~orward", U"~B~ackward"}, backward_ ? 1 : 0);

  d.add<tv::StaticText>(tv::Rect{3, y2, 20, 1}, U"Scope");
  d.add<tv::StaticText>(tv::Rect{31, y2, 20, 1}, U"Origin");
  auto* scope = d.add<tv::RadioButtons>(tv::Rect{3, y2 + 1, 26, 2},
                                        std::vector<std::u32string>{U"~G~lobal", U"~S~elected text"},
                                        selectedScope_ ? 1 : 0);
  auto* origin = d.add<tv::RadioButtons>(tv::Rect{31, y2 + 1, 24, 2},
                                         std::vector<std::u32string>{U"Fr~o~m cursor", U"~E~ntire scope"},
                                         entireOrigin_ ? 1 : 0);
  // Searching a selection only makes sense if there is one.
  Pos selA, selB;
  const bool haveSel = ed->selectionRange(selA, selB);
  if (haveSel && selA.line != selB.line) scope->value = scope->cur = 1;

  const int by = y2 + 4;
  if (replace) {
    d.add<tv::Button>(9, by, U"O~K~", tv::kOk, true);
    d.add<tv::Button>(22, by, U"Change ~a~ll", tv::kAll);
    d.add<tv::Button>(39, by, U"Cancel", tv::kCancel);
  } else {
    d.add<tv::Button>(18, by, U"O~K~", tv::kOk, true);
    d.add<tv::Button>(31, by, U"Cancel", tv::kCancel);
  }

  const int r = execModal(d);
  if (r == tv::kCancel) return r;
  findText_ = find->text();
  if (repl) replaceText_ = repl->text();
  searchOpt_ = {opts->values[0], opts->values[1], opts->values[2]};
  if (replace) promptReplace_ = opts->values[3];
  backward_ = dir->value == 1;
  entireOrigin_ = origin->value == 1;
  selectedScope_ = scope->value == 1 && haveSel;
  if (selectedScope_) {
    scopeLo_ = selA;
    scopeHi_ = selB;
  } else if (scope->value == 1) {
    showMessage(U"Nothing is selected, so the whole file is searched");
  }
  std::u32string err;
  if (!searcher_.set(findText_, searchOpt_, err)) {
    showMessage(err, true);
    return tv::kCancel;
  }
  return r;
}

void EditApp::cmdFind() {
  if (searchDialog(false) == tv::kCancel) return;
  lastSearch_ = LastSearch::Find;
  findNext(true);
}

void EditApp::cmdReplace() {
  if (EditorView* ed = editor(); ed && ed->readOnly) {
    showMessage(U"This window is read-only", true);
    return;
  }
  const int r = searchDialog(true);
  if (r == tv::kCancel) return;
  lastSearch_ = LastSearch::Replace;
  replaceRun(r == tv::kAll, true);
}

void EditApp::cmdSearchAgain() {
  if (lastSearch_ == LastSearch::Find) {
    findNext(false);
  } else if (lastSearch_ == LastSearch::Replace) {
    replaceRun(false, false);
  } else {
    cmdFind();
  }
}

bool EditApp::findNext(bool first) {
  EditorView* ed = editor();
  if (!ed || !searcher_.ready()) return false;
  const TextBuffer& b = ed->document().buf;
  Pos lo, hi;
  searchScope(b, lo, hi);
  const Pos cur = ed->cursorPos(), anc = ed->anchorPos();
  // The first search of a selection, or with "Entire scope", starts at the
  // scope's edge; otherwise just past the current selection.
  const bool fromEdge = first && (entireOrigin_ || selectedScope_);
  const Pos from = fromEdge ? (backward_ ? hi : lo) : (backward_ ? std::min(cur, anc) : std::max(cur, anc));
  SearchMatch m;
  if (searcher_.find(b, from, lo, hi, backward_, m)) {
    ed->select(m.a, m.b);
    return true;
  }
  if (!fromEdge && searcher_.find(b, backward_ ? hi : lo, lo, hi, backward_, m)) {
    ed->select(m.a, m.b);
    showMessage(backward_ ? U"Search went round to the end" : U"Search went round to the start");
    return true;
  }
  showMessage(inQuotes(findText_) + U" not found", true);
  return false;
}

void EditApp::replaceRun(bool all, bool first) {
  EditorView* ed = editor();
  if (!ed || !searcher_.ready()) return;
  if (ed->readOnly) {
    showMessage(U"This window is read-only", true);
    return;
  }
  const TextBuffer& b = ed->document().buf;
  Pos lo, hi;
  searchScope(b, lo, hi);
  const Pos cur = ed->cursorPos(), anc = ed->anchorPos();
  // A match already selected (by an earlier Find) counts, so start at the
  // selection's near edge.
  const bool fromEdge = first && (entireOrigin_ || selectedScope_);
  Pos pos = fromEdge ? (backward_ ? hi : lo) : (backward_ ? std::max(cur, anc) : std::min(cur, anc));

  bool doAll = all || !promptReplace_;
  int count = 0;
  std::vector<std::pair<Pos, Pos>> ranges;
  std::vector<std::u32string> texts;
  for (;;) {
    if (!selectedScope_) hi = b.endPos();
    SearchMatch m;
    if (!searcher_.find(b, pos, lo, hi, backward_, m, /*allowEmpty*/ true)) break;
    // Where to look next if this match is left alone; an empty match moves
    // on by a character so the loop always advances.
    Pos skip = backward_ ? (m.empty() ? prevChar(b, m.a) : m.a) : (m.empty() ? nextChar(b, m.b) : m.b);
    const bool stuck = m.empty() && skip == m.a;

    if (doAll) {
      ranges.push_back({m.a, m.b});
      texts.push_back(searcher_.expand(m, replaceText_));
      if (stuck) break;
      pos = skip;
      continue;
    }

    ed->select(m.a, m.b);
    int cx = 0, cy = 0;
    bool block = false;
    tv::MessageDialog ask(*theme_, U"Replace", U"Replace this occurrence?",
                          {{U"~Y~es", tv::kYes}, {U"~N~o", tv::kNo}, {U"~A~ll", tv::kAll}, {U"Cancel", tv::kCancel}},
                          tv::kCancel);
    if (ed->cursor(cx, cy, block)) ask.avoidRow = cy;
    const int r = execModal(ask);
    if (r == tv::kCancel) break;
    if (r == tv::kAll) {
      doAll = true;
      continue;  // finds this same match again and takes it with the rest
    }
    if (r == tv::kYes) {
      const Pos e = ed->replaceRange(m.a, m.b, searcher_.expand(m, replaceText_));
      ++count;
      if (selectedScope_) hi = afterReplace(hi, m.a, m.b, e);
      pos = backward_ ? (m.empty() ? prevChar(b, m.a) : m.a) : (m.empty() ? nextChar(b, e) : e);
      if (m.empty() && pos == (backward_ ? m.a : e)) break;
    } else {
      if (stuck) break;
      pos = skip;
    }
  }
  if (!ranges.empty()) {
    ed->replaceRanges(ranges, texts);
    count += static_cast<int>(ranges.size());
  }
  if (count == 0) {
    showMessage(inQuotes(findText_) + U" not found", true);
  } else {
    showMessage(U"Replaced " + utf::u32(std::to_string(count)) + (count == 1 ? U" occurrence" : U" occurrences"));
  }
}
