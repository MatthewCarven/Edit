#include "editor/editor_view.h"

#include "editor/syntax.h"

#include <algorithm>
#include <string>
#include <vector>

#include "platform/console.h"
#include "tv/dialogs.h"
#include "util/utf.h"

namespace {

bool isSpace(char32_t c) { return c == U' ' || c == U'\t'; }

int charClass(char32_t c) { return isSpace(c) ? 0 : isWordChar(c) ? 1 : 2; }

// Keep a position pointing at the same text after an insert or erase.
void adjustForInsert(Pos& p, Pos at, Pos end) {
  if (p < at) return;
  if (p.line == at.line) {
    p.col = end.col + (p.col - at.col);
    p.line = end.line;
  } else {
    p.line += end.line - at.line;
  }
}

void adjustForErase(Pos& p, Pos a, Pos b) {
  if (p <= a) return;
  if (p <= b) {
    p = a;
    return;
  }
  if (p.line == b.line) {
    p.col = a.col + (p.col - b.col);
    p.line = a.line;
  } else {
    p.line -= b.line - a.line;
  }
}

std::u32string num(int n) { return utf::u32(std::to_string(n)); }

}  // namespace

EditorView::EditorView(Document* doc, const tv::Theme* theme) : doc_(doc), theme_(theme) {}

void EditorView::setDocument(Document* doc) {
  doc_ = doc;
  cur_ = anchor_ = {};
  blockB_ = blockE_ = {};
  blockBSet_ = blockESet_ = blockShown_ = false;
  for (bool& m : markSet_) m = false;
  top_ = left_ = 0;
  prefVx_ = -1;
  lastEditKind_ = EditKind::Other;
  lastEditPos_ = {-1, -1};
  dragging_ = false;
}

tv::Rect EditorView::textRect() const {
  return {bounds.x + 1, bounds.y + 1, std::max(0, bounds.w - 2), std::max(0, bounds.h - 2)};
}

int EditorView::visualCol(int line, int col) const {
  const std::u32string& s = doc_->buf.line(line);
  const int n = std::min(col, static_cast<int>(s.size()));
  int vx = 0;
  for (int i = 0; i < n; ++i) vx += s[static_cast<std::size_t>(i)] == U'\t' ? tabSize - vx % tabSize : 1;
  return vx;
}

int EditorView::colFromVisual(int line, int vx) const {
  const std::u32string& s = doc_->buf.line(line);
  int x = 0;
  for (int i = 0; i < static_cast<int>(s.size()); ++i) {
    const int w = s[static_cast<std::size_t>(i)] == U'\t' ? tabSize - x % tabSize : 1;
    if (x + w > vx) return i;
    x += w;
  }
  return static_cast<int>(s.size());
}

Pos EditorView::posFromPoint(int x, int y) const {
  const tv::Rect t = textRect();
  const int line = std::clamp(top_ + (y - t.y), 0, doc_->buf.lineCount() - 1);
  const int vx = std::max(0, left_ + (x - t.x));
  return {line, colFromVisual(line, vx)};
}

int EditorView::maxTop() const { return std::max(0, doc_->buf.lineCount() - textRect().h); }

void EditorView::scrollBy(int lines) { top_ = std::clamp(top_ + lines, 0, maxTop()); }

void EditorView::scrollToCursor() {
  const tv::Rect t = textRect();
  if (t.h <= 0 || t.w <= 0) return;
  if (cur_.line < top_) {
    top_ = cur_.line;
  } else if (cur_.line >= top_ + t.h) {
    top_ = cur_.line - t.h + 1;
  }
  const int vx = visualCol(cur_.line, cur_.col);
  if (vx < left_) {
    left_ = vx;
  } else if (vx >= left_ + t.w) {
    left_ = vx - t.w + 1;
  }
}

void EditorView::moveTo(Pos p, bool extend, bool keepPrefX) {
  p = doc_->buf.clamp(p);
  cur_ = p;
  if (!extend) anchor_ = p;
  if (!keepPrefX) prefVx_ = -1;
  lastEditKind_ = EditKind::Other;  // the next keystroke starts a new undo step
  scrollToCursor();
}

void EditorView::moveVert(int lines, bool extend) {
  const int vx = prefVx_ >= 0 ? prefVx_ : visualCol(cur_.line, cur_.col);
  const int target = cur_.line + lines;
  Pos p;
  if (target < 0) {
    p = {0, 0};
  } else if (target >= doc_->buf.lineCount()) {
    p = doc_->buf.endPos();
  } else {
    p = {target, colFromVisual(target, vx)};
  }
  moveTo(p, extend, true);
  prefVx_ = vx;
}

bool EditorView::activeRange(Pos& a, Pos& b) const {
  if (hasSelection()) {
    a = std::min(cur_, anchor_);
    b = std::max(cur_, anchor_);
    return true;
  }
  if (blockVisible()) {
    a = blockB_;
    b = blockE_;
    return true;
  }
  return false;
}

void EditorView::selectedLines(int& l1, int& l2) const {
  if (hasSelection()) {
    const Pos a = std::min(cur_, anchor_);
    const Pos b = std::max(cur_, anchor_);
    l1 = a.line;
    l2 = b.line;
    if (b.col == 0 && l2 > l1) --l2;  // a selection ending at column 0 doesn't include that line
  } else {
    l1 = l2 = cur_.line;
  }
}

Pos EditorView::wordLeft(Pos p) const {
  const std::u32string& s = doc_->buf.line(p.line);
  if (p.col == 0) return p.line > 0 ? Pos{p.line - 1, doc_->buf.lineLength(p.line - 1)} : p;
  int c = p.col - 1;
  while (c > 0 && isSpace(s[static_cast<std::size_t>(c)])) --c;
  const int cls = charClass(s[static_cast<std::size_t>(c)]);
  while (c > 0 && charClass(s[static_cast<std::size_t>(c - 1)]) == cls) --c;
  return {p.line, c};
}

Pos EditorView::wordRight(Pos p) const {
  const std::u32string& s = doc_->buf.line(p.line);
  const int n = static_cast<int>(s.size());
  if (p.col >= n) return p.line + 1 < doc_->buf.lineCount() ? Pos{p.line + 1, 0} : p;
  int c = p.col;
  const int cls = charClass(s[static_cast<std::size_t>(c)]);
  while (c < n && charClass(s[static_cast<std::size_t>(c)]) == cls) ++c;
  while (c < n && isSpace(s[static_cast<std::size_t>(c)])) ++c;
  return {p.line, c};
}

void EditorView::wordAt(Pos p, Pos& a, Pos& b) const {
  const std::u32string& s = doc_->buf.line(p.line);
  const int n = static_cast<int>(s.size());
  if (n == 0) {
    a = b = {p.line, 0};
    return;
  }
  const int i = std::min(p.col, n - 1);
  const int cls = charClass(s[static_cast<std::size_t>(i)]);
  int lo = i, hi = i + 1;
  while (lo > 0 && charClass(s[static_cast<std::size_t>(lo - 1)]) == cls) --lo;
  while (hi < n && charClass(s[static_cast<std::size_t>(hi)]) == cls) ++hi;
  a = {p.line, lo};
  b = {p.line, hi};
}

int EditorView::firstNonBlank(int line) const {
  const std::u32string& s = doc_->buf.line(line);
  int i = 0;
  while (i < static_cast<int>(s.size()) && isSpace(s[static_cast<std::size_t>(i)])) ++i;
  return i;
}

void EditorView::message(const std::u32string& m, bool error) {
  if (onMessage) onMessage(m, error);
}

// --- edits ---

void EditorView::beginEdit(EditKind kind, bool tryMerge) {
  doc_->beginStep(kind, {cur_, anchor_}, tryMerge && lastEditKind_ == kind && cur_ == lastEditPos_);
}

void EditorView::endEdit(EditKind kind) {
  doc_->endStep({cur_, anchor_});
  lastEditKind_ = kind;
  lastEditPos_ = cur_;
  prefVx_ = -1;
  scrollToCursor();
}

Pos EditorView::ins(Pos at, std::u32string_view text) {
  at = doc_->buf.clamp(at);
  const Pos end = doc_->insert(at, text);
  adjustForInsert(blockB_, at, end);
  adjustForInsert(blockE_, at, end);
  for (Pos& m : marks_) adjustForInsert(m, at, end);
  return end;
}

void EditorView::del(Pos a, Pos b) {
  a = doc_->buf.clamp(a);
  b = doc_->buf.clamp(b);
  if (b < a) std::swap(a, b);
  doc_->erase(a, b);
  adjustForErase(blockB_, a, b);
  adjustForErase(blockE_, a, b);
  for (Pos& m : marks_) adjustForErase(m, a, b);
}

void EditorView::deleteSelection() {
  const Pos a = std::min(cur_, anchor_);
  const Pos b = std::max(cur_, anchor_);
  del(a, b);
  cur_ = anchor_ = a;
}

void EditorView::clampMarks() {
  const TextBuffer& b = doc_->buf;
  cur_ = b.clamp(cur_);
  anchor_ = b.clamp(anchor_);
  blockB_ = b.clamp(blockB_);
  blockE_ = b.clamp(blockE_);
}

void EditorView::indentLines(int l1, int l2, bool indent) {
  const std::u32string unit = useTabs ? std::u32string(U"\t") : std::u32string(static_cast<std::size_t>(tabSize), U' ');
  // Marks sitting at column 0 of an affected line stay at column 0, so a
  // selection of whole lines stays whole.
  auto atCol0 = [&](const Pos& p) { return p.col == 0 && p.line >= l1 && p.line <= l2; };
  const bool c0 = atCol0(cur_), a0 = atCol0(anchor_), b0 = atCol0(blockB_), e0 = atCol0(blockE_);

  beginEdit(EditKind::Other, false);
  for (int l = l1; l <= l2; ++l) {
    const std::u32string& s = doc_->buf.line(l);
    if (indent) {
      if (s.empty()) continue;
      const Pos at{l, 0};
      const Pos e = ins(at, unit);
      adjustForInsert(cur_, at, e);
      adjustForInsert(anchor_, at, e);
    } else {
      int n = 0;
      if (!s.empty() && s[0] == U'\t') {
        n = 1;
      } else {
        while (n < tabSize && n < static_cast<int>(s.size()) && s[static_cast<std::size_t>(n)] == U' ') ++n;
      }
      if (n == 0) continue;
      const Pos a{l, 0}, b{l, n};
      del(a, b);
      adjustForErase(cur_, a, b);
      adjustForErase(anchor_, a, b);
    }
  }
  if (c0) cur_.col = 0;
  if (a0) anchor_.col = 0;
  if (b0) blockB_.col = 0;
  if (e0) blockE_.col = 0;
  endEdit(EditKind::Other);
}

void EditorView::moveLines(int dir) {
  int l1, l2;
  selectedLines(l1, l2);
  const TextBuffer& b = doc_->buf;
  if ((dir < 0 && l1 == 0) || (dir > 0 && l2 >= b.lineCount() - 1)) return;
  const int r1 = dir < 0 ? l1 - 1 : l1;
  const int r2 = dir < 0 ? l2 : l2 + 1;
  std::vector<std::u32string> lines;
  for (int l = r1; l <= r2; ++l) lines.push_back(b.line(l));
  if (dir < 0) {
    std::rotate(lines.begin(), lines.begin() + 1, lines.end());
  } else {
    std::rotate(lines.begin(), lines.end() - 1, lines.end());
  }
  std::u32string joined;
  for (std::size_t i = 0; i < lines.size(); ++i) {
    if (i) joined += U'\n';
    joined += lines[i];
  }
  const Pos savedCur = cur_, savedAnchor = anchor_;
  beginEdit(EditKind::Other, false);
  del({r1, 0}, {r2, b.lineLength(r2)});
  ins({r1, 0}, joined);
  cur_ = b.clamp({savedCur.line + dir, savedCur.col});
  anchor_ = b.clamp({savedAnchor.line + dir, savedAnchor.col});
  endEdit(EditKind::Other);
}

void EditorView::typeChar(char32_t ch) {
  // Typing merges into one undo step per word: a space followed by a letter
  // starts a new one.
  const bool merge = !hasSelection() && !(isSpace(lastTyped_) && !isSpace(ch));
  beginEdit(EditKind::Typing, merge);
  if (hasSelection()) deleteSelection();
  if (overwrite_ && cur_.col < doc_->buf.lineLength(cur_.line)) del(cur_, {cur_.line, cur_.col + 1});
  cur_ = anchor_ = ins(cur_, std::u32string(1, ch));
  endEdit(EditKind::Typing);
  lastTyped_ = ch;
}

void EditorView::pasteText(std::u32string text) {
  std::u32string clean;
  clean.reserve(text.size());
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == U'\r') {
      if (i + 1 < text.size() && text[i + 1] == U'\n') ++i;
      clean.push_back(U'\n');
    } else {
      clean.push_back(text[i]);
    }
  }
  if (clean.empty()) return;
  beginEdit(EditKind::Paste, false);
  if (hasSelection()) deleteSelection();
  cur_ = anchor_ = ins(cur_, clean);
  endEdit(EditKind::Paste);
  lastTyped_ = 0;
}

void EditorView::gotoLine(int oneBased) {
  const int line = std::clamp(oneBased - 1, 0, doc_->buf.lineCount() - 1);
  moveTo({line, 0}, false);
  top_ = std::clamp(line - textRect().h / 2, 0, maxTop());
}

bool EditorView::exec(Cmd c, bool extend) {
  const TextBuffer& b = doc_->buf;
  const tv::Rect t = textRect();
  const int page = std::max(1, t.h - 1);
  const int count = b.lineCount();
  const int line = cur_.line;
  const int len = b.lineLength(line);

  if (c >= Cmd::SetMark0 && c <= Cmd::SetMark9) {
    const int n = static_cast<int>(c) - static_cast<int>(Cmd::SetMark0);
    marks_[n] = cur_;
    markSet_[n] = true;
    message(U"Bookmark " + num(n) + U" set: Ctrl+Q " + num(n) + U" comes back here");
    return true;
  }
  if (c >= Cmd::GotoMark0 && c <= Cmd::GotoMark9) {
    const int n = static_cast<int>(c) - static_cast<int>(Cmd::GotoMark0);
    if (!markSet_[n]) {
      message(U"Bookmark " + num(n) + U" isn't set (Ctrl+K " + num(n) + U" sets it)", true);
      return true;
    }
    moveTo(marks_[n], extend);
    return true;
  }
  if (c == Cmd::MatchBracket) {
    Pos a, m;
    if (!bracketPair(a, m)) {
      message(U"No matching bracket here", true);
      return true;
    }
    moveTo(m, extend);
    return true;
  }

  switch (c) {
    // --- movement ---
    case Cmd::CharLeft:
      if (!extend && hasSelection()) {
        moveTo(std::min(cur_, anchor_), false);
      } else if (cur_.col > 0) {
        moveTo({line, cur_.col - 1}, extend);
      } else if (line > 0) {
        moveTo({line - 1, b.lineLength(line - 1)}, extend);
      }
      return true;
    case Cmd::CharRight:
      if (!extend && hasSelection()) {
        moveTo(std::max(cur_, anchor_), false);
      } else if (cur_.col < len) {
        moveTo({line, cur_.col + 1}, extend);
      } else if (line + 1 < count) {
        moveTo({line + 1, 0}, extend);
      }
      return true;
    case Cmd::LineUp:
      moveVert(-1, extend);
      return true;
    case Cmd::LineDown:
      moveVert(1, extend);
      return true;
    case Cmd::WordLeft:
      moveTo(wordLeft(cur_), extend);
      return true;
    case Cmd::WordRight:
      moveTo(wordRight(cur_), extend);
      return true;
    case Cmd::LineStart: {
      // Smart Home: first to the indentation, then to column 0.
      const int f = firstNonBlank(line);
      moveTo({line, cur_.col == f ? 0 : f}, extend);
      return true;
    }
    case Cmd::LineEnd:
      moveTo({line, len}, extend);
      return true;
    case Cmd::PageUp:
      top_ = std::max(0, top_ - page);
      moveVert(-page, extend);
      return true;
    case Cmd::PageDown:
      top_ = std::min(maxTop(), top_ + page);
      moveVert(page, extend);
      return true;
    case Cmd::FileStart:
      moveTo({0, 0}, extend);
      return true;
    case Cmd::FileEnd:
      moveTo(b.endPos(), extend);
      return true;
    case Cmd::WindowTop:
      moveVert(top_ - line, extend);
      return true;
    case Cmd::WindowBottom:
      moveVert(std::min(top_ + t.h - 1, count - 1) - line, extend);
      return true;
    case Cmd::ScrollUp:
      scrollBy(-1);
      if (cur_.line >= top_ + t.h) moveVert(top_ + t.h - 1 - cur_.line, extend);
      return true;
    case Cmd::ScrollDown:
      scrollBy(1);
      if (cur_.line < top_) moveVert(top_ - cur_.line, extend);
      return true;
    case Cmd::GotoBlockBegin:
      if (blockBSet_) moveTo(blockB_, extend);
      return true;
    case Cmd::GotoBlockEnd:
      if (blockESet_) moveTo(blockE_, extend);
      return true;

    // --- editing ---
    case Cmd::NewLine: {
      beginEdit(EditKind::Other, false);
      if (hasSelection()) deleteSelection();
      std::u32string text = U"\n";
      if (autoIndent) {
        const std::u32string& s = b.line(cur_.line);
        const bool blankLine = !s.empty() && std::all_of(s.begin(), s.end(), isSpace);
        if (blankLine && cur_.col == static_cast<int>(s.size())) {
          // Enter on a line holding only indentation: carry the indentation
          // down and leave no trailing spaces behind.
          text += s;
          del({cur_.line, 0}, {cur_.line, cur_.col});
          cur_ = anchor_ = {cur_.line, 0};
        } else {
          int n = 0;
          while (n < cur_.col && n < static_cast<int>(s.size()) && isSpace(s[static_cast<std::size_t>(n)])) ++n;
          text += s.substr(0, static_cast<std::size_t>(n));
        }
      }
      cur_ = anchor_ = ins(cur_, text);
      endEdit(EditKind::Other);
      return true;
    }
    case Cmd::Tab: {
      if (hasSelection() && cur_.line != anchor_.line) {
        int l1, l2;
        selectedLines(l1, l2);
        indentLines(l1, l2, true);
        return true;
      }
      beginEdit(EditKind::Other, false);
      if (hasSelection()) deleteSelection();
      const std::u32string unit =
          useTabs ? std::u32string(U"\t")
                  : std::u32string(static_cast<std::size_t>(tabSize - visualCol(cur_.line, cur_.col) % tabSize), U' ');
      cur_ = anchor_ = ins(cur_, unit);
      endEdit(EditKind::Other);
      return true;
    }
    case Cmd::BackTab: {
      int l1, l2;
      selectedLines(l1, l2);
      indentLines(l1, l2, false);
      return true;
    }
    case Cmd::Backspace: {
      if (hasSelection()) {
        beginEdit(EditKind::Other, false);
        deleteSelection();
        endEdit(EditKind::Other);
        return true;
      }
      if (cur_ == Pos{0, 0}) return true;
      Pos from;
      if (cur_.col == 0) {
        from = {line - 1, b.lineLength(line - 1)};
      } else {
        // In indentation made of spaces, Backspace removes one indent level.
        const std::u32string& s = b.line(line);
        bool allSpaces = !useTabs;
        for (int i = 0; i < cur_.col && allSpaces; ++i) allSpaces = s[static_cast<std::size_t>(i)] == U' ';
        const int n = allSpaces ? (cur_.col - 1) % tabSize + 1 : 1;
        from = {line, cur_.col - n};
      }
      beginEdit(EditKind::Backspace, true);
      del(from, cur_);
      cur_ = anchor_ = from;
      endEdit(EditKind::Backspace);
      return true;
    }
    case Cmd::Delete: {
      if (hasSelection()) {
        beginEdit(EditKind::Other, false);
        deleteSelection();
        endEdit(EditKind::Other);
        return true;
      }
      Pos to;
      if (cur_.col < len) {
        to = {line, cur_.col + 1};
      } else if (line + 1 < count) {
        to = {line + 1, 0};
      } else {
        return true;
      }
      beginEdit(EditKind::Delete, true);
      del(cur_, to);
      anchor_ = cur_;
      endEdit(EditKind::Delete);
      return true;
    }
    case Cmd::DelWordLeft:
    case Cmd::DelWordRight: {
      beginEdit(EditKind::Other, false);
      if (hasSelection()) {
        deleteSelection();
      } else if (c == Cmd::DelWordLeft) {
        const Pos from = wordLeft(cur_);
        del(from, cur_);
        cur_ = anchor_ = from;
      } else {
        del(cur_, wordRight(cur_));
        anchor_ = cur_;
      }
      endEdit(EditKind::Other);
      return true;
    }
    case Cmd::DelLine: {
      const int vx = visualCol(line, cur_.col);
      beginEdit(EditKind::Other, false);
      if (count == 1) {
        del({0, 0}, {0, len});
      } else if (line + 1 < count) {
        del({line, 0}, {line + 1, 0});
      } else {
        del({line - 1, b.lineLength(line - 1)}, {line, len});
      }
      const int nl = std::min(line, b.lineCount() - 1);
      cur_ = anchor_ = {nl, colFromVisual(nl, vx)};
      endEdit(EditKind::Other);
      return true;
    }
    case Cmd::DelToEol:
      if (cur_.col < len) {
        beginEdit(EditKind::Other, false);
        del(cur_, {line, len});
        anchor_ = cur_;
        endEdit(EditKind::Other);
      }
      return true;
    case Cmd::ToggleInsert:
      overwrite_ = !overwrite_;
      return true;
    case Cmd::DuplicateLine: {
      beginEdit(EditKind::Other, false);
      if (hasSelection()) {
        const Pos a = std::min(cur_, anchor_), e = std::max(cur_, anchor_);
        const std::u32string text = b.text(a, e);
        anchor_ = e;
        cur_ = ins(e, text);
      } else {
        const std::u32string text = U"\n" + b.line(line);
        ins({line, len}, text);
        cur_ = anchor_ = {line + 1, cur_.col};
      }
      endEdit(EditKind::Other);
      return true;
    }
    case Cmd::MoveLineUp:
      moveLines(-1);
      return true;
    case Cmd::MoveLineDown:
      moveLines(1);
      return true;
    case Cmd::SelectAll:
      anchor_ = {0, 0};
      cur_ = b.endPos();
      prefVx_ = -1;
      lastEditKind_ = EditKind::Other;
      scrollToCursor();
      return true;
    case Cmd::ClearSelection:
      anchor_ = cur_;
      return true;
    case Cmd::Copy:
    case Cmd::Cut: {
      Pos a, e;
      if (!activeRange(a, e)) {
        message(U"Nothing is selected");
        return true;
      }
      if (!plat::clipboardSet(b.text(a, e))) {
        message(U"Couldn't open the clipboard (another program has it?)", true);
        return true;
      }
      if (c == Cmd::Cut) {
        beginEdit(EditKind::Other, false);
        del(a, e);
        cur_ = anchor_ = a;
        endEdit(EditKind::Other);
      }
      return true;
    }
    case Cmd::Paste: {
      std::u32string text;
      if (!plat::clipboardGet(text) || text.empty()) {
        message(U"The clipboard has no text in it");
        return true;
      }
      pasteText(std::move(text));
      return true;
    }
    case Cmd::Undo:
    case Cmd::Redo: {
      SelState s{};
      const bool ok = c == Cmd::Undo ? doc_->undo(s) : doc_->redo(s);
      if (!ok) {
        message(c == Cmd::Undo ? U"Nothing to undo" : U"Nothing to redo");
        return true;
      }
      cur_ = s.cursor;
      anchor_ = s.anchor;
      clampMarks();
      lastEditKind_ = EditKind::Other;
      lastEditPos_ = {-1, -1};
      prefVx_ = -1;
      scrollToCursor();
      return true;
    }

    // --- Borland blocks ---
    case Cmd::BlockBegin:
      blockB_ = cur_;
      blockBSet_ = true;
      blockShown_ = blockESet_;
      return true;
    case Cmd::BlockEnd:
      blockE_ = cur_;
      blockESet_ = true;
      blockShown_ = blockBSet_;
      return true;
    case Cmd::BlockHide:
      if (blockBSet_ && blockESet_) blockShown_ = !blockShown_;
      return true;
    case Cmd::MarkWord:
      wordAt(cur_, blockB_, blockE_);
      blockBSet_ = blockESet_ = blockShown_ = true;
      return true;
    case Cmd::MarkLine:
      blockB_ = {line, 0};
      blockE_ = line + 1 < count ? Pos{line + 1, 0} : Pos{line, len};
      blockBSet_ = blockESet_ = blockShown_ = true;
      return true;
    case Cmd::BlockCopy:
    case Cmd::BlockMove:
    case Cmd::BlockDelete: {
      if (!blockVisible()) {
        message(U"No block is marked (Ctrl+K B and Ctrl+K K mark one)");
        return true;
      }
      const Pos B = blockB_, E = blockE_;
      if (c == Cmd::BlockMove && cur_ > B && cur_ < E) {
        message(U"Can't move a block inside itself", true);
        return true;
      }
      const std::u32string text = b.text(B, E);
      beginEdit(EditKind::Other, false);
      if (c == Cmd::BlockDelete) {
        del(B, E);
        adjustForErase(cur_, B, E);
        anchor_ = cur_;
        blockShown_ = false;
      } else {
        Pos at = cur_;
        if (c == Cmd::BlockMove) {
          del(B, E);
          adjustForErase(at, B, E);
        }
        const Pos e = ins(at, text);
        blockB_ = at;
        blockE_ = e;
        cur_ = anchor_ = at;
      }
      endEdit(EditKind::Other);
      return true;
    }
    case Cmd::BlockIndent:
    case Cmd::BlockUnindent: {
      int l1, l2;
      if (hasSelection()) {
        selectedLines(l1, l2);
      } else if (blockVisible()) {
        l1 = blockB_.line;
        l2 = blockE_.line;
        if (blockE_.col == 0 && l2 > l1) --l2;
      } else {
        l1 = l2 = line;
      }
      indentLines(l1, l2, c == Cmd::BlockIndent);
      return true;
    }

    default:
      return false;
  }
}

// --- brackets ---

namespace {
int bracketDir(char32_t c, char32_t& other) {
  switch (c) {
    case U'(': other = U')'; return 1;
    case U'[': other = U']'; return 1;
    case U'{': other = U'}'; return 1;
    case U')': other = U'('; return -1;
    case U']': other = U'['; return -1;
    case U'}': other = U'{'; return -1;
    default: return 0;
  }
}
}  // namespace

bool EditorView::findMatch(Pos at, Pos& match) const {
  const TextBuffer& b = doc_->buf;
  if (at.col >= b.lineLength(at.line)) return false;
  const char32_t c = b.line(at.line)[static_cast<std::size_t>(at.col)];
  char32_t other = 0;
  const int dir = bracketDir(c, other);
  if (!dir) return false;
  int depth = 0;
  int budget = 500000;  // characters to look through before giving up
  Pos p = at;
  for (;;) {
    const char32_t d = b.line(p.line)[static_cast<std::size_t>(p.col)];
    if (d == c) ++depth;
    if (d == other && --depth == 0) {
      match = p;
      return true;
    }
    if (--budget <= 0) return false;
    if (dir > 0) {
      if (++p.col >= b.lineLength(p.line)) {
        do {
          if (++p.line >= b.lineCount()) return false;
        } while (b.lineLength(p.line) == 0);
        p.col = 0;
      }
    } else if (--p.col < 0) {
      do {
        if (--p.line < 0) return false;
      } while (b.lineLength(p.line) == 0);
      p.col = b.lineLength(p.line) - 1;
    }
  }
}

bool EditorView::bracketPair(Pos& a, Pos& b) const {
  if (findMatch(cur_, b)) {
    a = cur_;
    return true;
  }
  if (cur_.col > 0 && findMatch({cur_.line, cur_.col - 1}, b)) {
    a = {cur_.line, cur_.col - 1};
    return true;
  }
  return false;
}

// --- Find and Replace ---

std::u32string EditorView::singleLineSelection() const {
  if (!hasSelection()) return {};
  const Pos a = std::min(cur_, anchor_), b = std::max(cur_, anchor_);
  if (a.line != b.line) return {};
  return doc_->buf.text(a, b);
}

void EditorView::select(Pos a, Pos b) {
  anchor_ = doc_->buf.clamp(a);
  cur_ = doc_->buf.clamp(b);
  prefVx_ = -1;
  lastEditKind_ = EditKind::Other;
  const tv::Rect t = textRect();
  if (cur_.line < top_ || cur_.line >= top_ + t.h) top_ = std::clamp(cur_.line - t.h / 2, 0, maxTop());
  scrollToCursor();
}

Pos EditorView::replaceRange(Pos a, Pos b, std::u32string_view text) {
  beginEdit(EditKind::Other, false);
  del(a, b);
  const Pos e = ins(a, text);
  cur_ = anchor_ = e;
  endEdit(EditKind::Other);
  return e;
}

void EditorView::replaceRanges(const std::vector<std::pair<Pos, Pos>>& ranges,
                               const std::vector<std::u32string>& texts) {
  if (ranges.empty()) return;
  std::vector<std::size_t> order(ranges.size());
  for (std::size_t i = 0; i < order.size(); ++i) order[i] = i;
  // Back to front, so the positions still to do stay valid.
  std::sort(order.begin(), order.end(), [&](std::size_t x, std::size_t y) { return ranges[y].first < ranges[x].first; });
  beginEdit(EditKind::Other, false);
  Pos last = order.empty() ? Pos{} : ranges[order.front()].first;
  bool first = true;
  for (const std::size_t i : order) {
    const Pos a = ranges[i].first, b = ranges[i].second;
    del(a, b);
    adjustForErase(last, a, b);
    const Pos e = ins(a, texts[i]);
    if (first) {
      last = e;  // the cursor ends after the last replacement in the file
      first = false;
    } else {
      adjustForInsert(last, a, e);
    }
  }
  cur_ = anchor_ = doc_->buf.clamp(last);
  endEdit(EditKind::Other);
}

// --- mouse ---

void EditorView::vScrollClick(int y) {
  const tv::Rect t = textRect();
  const int page = std::max(1, t.h - 1);
  if (y == t.y) {
    scrollBy(-1);
  } else if (y == t.bottom() - 1) {
    scrollBy(1);
  } else {
    const int track = t.h - 3;
    const int mt = maxTop();
    const int thumbY = t.y + 1 + (mt > 0 && track > 0 ? track * top_ / mt : 0);
    scrollBy(y < thumbY ? -page : page);
  }
}

void EditorView::hScrollClick(int x) {
  const int hx0 = bounds.x + 18;
  const int hw = bounds.right() - 1 - hx0;
  const int half = std::max(1, textRect().w / 2);
  if (x == hx0) {
    left_ = std::max(0, left_ - 1);
  } else if (x == hx0 + hw - 1) {
    ++left_;
  } else if (x < hx0 + hw / 2) {
    left_ = std::max(0, left_ - half);
  } else {
    left_ += half;
  }
}

bool EditorView::handleEvent(const tv::Event& e) {
  if (e.type != tv::EventType::Mouse) return false;
  const tv::MouseEvent& m = e.mouse;
  const tv::Rect t = textRect();

  if (m.kind == tv::MouseKind::Wheel) {
    scrollBy(m.wheel * 3);
    return true;
  }
  if (m.kind == tv::MouseKind::Down && m.button == 1) {
    if (m.x == bounds.right() - 1 && m.y >= t.y && m.y < t.bottom()) {
      vScrollClick(m.y);
      return true;
    }
    if (m.y == bounds.bottom() - 1 && m.x >= bounds.x + 18 && m.x < bounds.right() - 1) {
      hScrollClick(m.x);
      return true;
    }
    if (!t.contains(m.x, m.y)) return false;
    const Pos p = posFromPoint(m.x, m.y);
    if ((m.mods & tv::ModShift) && m.clicks == 1) {
      cur_ = p;  // extend from the existing anchor
      dragMode_ = 1;
    } else if (m.clicks == 2) {
      wordAt(p, dragA_, dragB_);
      anchor_ = dragA_;
      cur_ = dragB_;
      dragMode_ = 2;
    } else if (m.clicks == 3) {
      dragA_ = {p.line, 0};
      dragB_ = p.line + 1 < doc_->buf.lineCount() ? Pos{p.line + 1, 0} : Pos{p.line, doc_->buf.lineLength(p.line)};
      anchor_ = dragA_;
      cur_ = dragB_;
      dragMode_ = 3;
    } else {
      cur_ = anchor_ = p;
      dragMode_ = 1;
    }
    dragging_ = true;
    prefVx_ = -1;
    lastEditKind_ = EditKind::Other;
    scrollToCursor();
    return true;
  }
  if (m.kind == tv::MouseKind::Move && dragging_ && (m.buttons & 1)) {
    const Pos p = posFromPoint(m.x, m.y);
    if (dragMode_ == 1) {
      cur_ = p;
    } else {
      Pos a, b;
      if (dragMode_ == 2) {
        wordAt(p, a, b);
      } else {
        a = {p.line, 0};
        b = p.line + 1 < doc_->buf.lineCount() ? Pos{p.line + 1, 0} : Pos{p.line, doc_->buf.lineLength(p.line)};
      }
      if (p < dragA_) {
        anchor_ = dragB_;
        cur_ = a;
      } else {
        anchor_ = dragA_;
        cur_ = std::max(b, dragB_);
      }
    }
    scrollToCursor();
    return true;
  }
  if (m.kind == tv::MouseKind::Up && m.button == 1 && dragging_) {
    dragging_ = false;
    return true;
  }
  return false;
}

// --- drawing ---

bool EditorView::cursor(int& x, int& y, bool& block) const {
  const tv::Rect t = textRect();
  const int cx = t.x + visualCol(cur_.line, cur_.col) - left_;
  const int cy = t.y + cur_.line - top_;
  if (!t.contains(cx, cy)) return false;
  x = cx;
  y = cy;
  block = overwrite_;
  return true;
}

void EditorView::draw(tv::ScreenBuffer& sb) {
  const tv::Theme& T = *theme_;
  const tv::Rect r = bounds;
  if (r.w < 8 || r.h < 3) return;
  const TextBuffer& b = doc_->buf;
  const tv::Attr frameAttr = dragging ? T.frameDrag : active ? T.frameActive : T.framePassive;

  sb.fill(r, U' ', T.text);
  sb.frame(r, frameAttr, active && !dragging);

  // Title: the full path, as Turbo C++ shows it, or just the name if the
  // path won't fit between the frame icons.
  std::u32string title = doc_->untitled() ? doc_->displayName() : doc_->path.u32string();
  if (static_cast<int>(title.size()) > r.w - 12) title = doc_->displayName();
  tv::drawFrameTitle(sb, r, title, dragging ? T.frameDrag : active ? T.title : T.framePassive);
  if (active && !dragging) {
    sb.put(r.x + 2, r.y, U'[', frameAttr);
    sb.put(r.x + 3, r.y, U'■', T.frameIcon);
    sb.put(r.x + 4, r.y, U']', frameAttr);
    sb.put(r.right() - 5, r.y, U'[', frameAttr);
    sb.put(r.right() - 4, r.y, zoomed ? U'↕' : U'↑', T.frameIcon);
    sb.put(r.right() - 3, r.y, U']', frameAttr);
  }
  if (windowNumber > 0 && windowNumber < 10) {
    sb.put(r.right() - 7, r.y, static_cast<char32_t>(U'0' + windowNumber), frameAttr);
  }

  // Bottom frame: modified marker and line:column, as Turbo C++ shows them.
  if (doc_->modified()) sb.put(r.x + 1, r.bottom() - 1, U'*', active ? T.frameIcon : frameAttr);
  const std::u32string pos = U" " + num(cur_.line + 1) + U":" + num(visualCol(cur_.line, cur_.col) + 1) + U" ";
  sb.text(r.x + 3, r.bottom() - 1, pos, frameAttr, 14);

  const tv::Rect t = textRect();
  Pos sa{}, se{};
  const bool sel = hasSelection();
  if (sel) {
    sa = std::min(cur_, anchor_);
    se = std::max(cur_, anchor_);
  }
  const bool blk = blockVisible();
  auto selected = [&](Pos p) {
    return (sel && p >= sa && p < se) || (blk && p >= blockB_ && p < blockE_);
  };

  // Syntax colouring: bring the cached line-start states up to the last
  // visible line, then colour each visible line from its state.
  const Language* lang = syntax ? languageFor(doc_->path) : nullptr;
  if (lang) {
    Document& d = *doc_;
    if (d.synLang != lang) {
      d.synLang = lang;
      d.synValid = 0;
    }
    d.synState.resize(static_cast<std::size_t>(b.lineCount()) + 1, 0);
    d.synState[0] = 0;
    const int last = std::min(b.lineCount() - 1, top_ + t.h - 1);
    std::vector<Tok> scratch;
    for (int li = d.synValid; li < last; ++li) {
      d.synState[static_cast<std::size_t>(li) + 1] =
          highlightLine(*lang, b.line(li), d.synState[static_cast<std::size_t>(li)], scratch);
    }
    d.synValid = std::max(d.synValid, last);
  }
  auto tokenAttr = [&T](Tok k) {
    switch (k) {
      case Tok::Keyword: return T.synKeyword;
      case Tok::Type: return T.synType;
      case Tok::Comment: return T.synComment;
      case Tok::String: return T.synString;
      case Tok::Number: return T.synNumber;
      case Tok::Preproc: return T.synPreproc;
      default: return T.text;
    }
  };
  Pos brA{-1, -1}, brB{-1, -1};
  if (active) bracketPair(brA, brB);
  std::vector<Tok> toks;

  int widest = 0;
  const tv::Rect outerClip = sb.clip();
  sb.setClip(t.intersect(outerClip));
  for (int row = 0; row < t.h; ++row) {
    const int li = top_ + row;
    if (li >= b.lineCount()) break;
    const std::u32string& s = b.line(li);
    const int y = t.y + row;
    if (lang) {
      highlightLine(*lang, s, doc_->synState[static_cast<std::size_t>(li)], toks);
    } else {
      toks.clear();
    }
    int vx = 0;
    for (int i = 0; i <= static_cast<int>(s.size()); ++i) {
      const Pos p{li, i};
      if (i == static_cast<int>(s.size())) {
        // Show a selected line break as one highlighted cell.
        if (selected(p)) sb.put(t.x + vx - left_, y, U' ', T.selected);
        break;
      }
      const char32_t ch = s[static_cast<std::size_t>(i)];
      const int w = ch == U'\t' ? tabSize - vx % tabSize : 1;
      if (vx + w > left_ && vx - left_ < t.w) {
        tv::Attr a = T.text;
        if (selected(p)) {
          a = T.selected;
        } else if (p == brA || p == brB) {
          a = T.bracket;
        } else if (i < static_cast<int>(toks.size())) {
          a = tokenAttr(toks[static_cast<std::size_t>(i)]);
        }
        for (int k = 0; k < w; ++k) sb.put(t.x + vx + k - left_, y, ch == U'\t' ? U' ' : ch, a);
      }
      vx += w;
    }
    widest = std::max(widest, vx);
  }
  sb.setClip(outerClip);

  if (active && !dragging) {
    tv::drawVScrollBar(sb, r.right() - 1, t.y, t.h, top_, maxTop(), T);
    const int hx0 = r.x + 18;
    const int hw = r.right() - 1 - hx0;
    if (hw >= 5) tv::drawHScrollBar(sb, hx0, r.bottom() - 1, hw, left_, std::max(left_, widest - t.w), T);
  }
}
