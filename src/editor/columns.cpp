#include "editor/columns.h"

#include <algorithm>

#include "util/utf.h"

int charCells(char32_t c, int vx, int tabSize) {
  if (c == U'\t') return tabSize - vx % tabSize;
  return utf::charWidth(c);
}

int visualCol(const std::u32string& s, int col, int tabSize) {
  const int n = std::min(col, static_cast<int>(s.size()));
  int vx = 0;
  for (int i = 0; i < n; ++i) vx += charCells(s[static_cast<std::size_t>(i)], vx, tabSize);
  return vx;
}

int colAtVisual(const std::u32string& s, int vx, int tabSize) {
  int x = 0;
  for (int i = 0; i < static_cast<int>(s.size()); ++i) {
    const int w = charCells(s[static_cast<std::size_t>(i)], x, tabSize);
    if (x + w > vx) return i;
    x += w;
  }
  return static_cast<int>(s.size());
}

int colAtOrAfterVisual(const std::u32string& s, int vx, int tabSize) {
  int x = 0;
  for (int i = 0; i < static_cast<int>(s.size()); ++i) {
    if (x >= vx) return i;
    x += charCells(s[static_cast<std::size_t>(i)], x, tabSize);
  }
  return static_cast<int>(s.size());
}

std::vector<ColumnSpan> columnSpans(const TextBuffer& b, const ColumnRect& r, int tabSize) {
  std::vector<ColumnSpan> out;
  const int l1 = std::max(0, r.line1);
  const int l2 = std::min(b.lineCount() - 1, r.line2);
  for (int l = l1; l <= l2; ++l) {
    const std::u32string& s = b.line(l);
    out.push_back({l, colAtOrAfterVisual(s, r.vx1, tabSize), colAtOrAfterVisual(s, r.vx2, tabSize)});
  }
  return out;
}

std::vector<std::u32string> columnCopy(const TextBuffer& b, const ColumnRect& r, int tabSize) {
  std::vector<std::u32string> out;
  const int width = std::max(0, r.vx2 - r.vx1);
  for (const ColumnSpan& sp : columnSpans(b, r, tabSize)) {
    const std::u32string& s = b.line(sp.line);
    std::u32string t;
    if (sp.c1 < sp.c2) {
      // A wide character or tab straddling the left edge is left out; keep
      // the rest where it was.
      t.assign(static_cast<std::size_t>(std::max(0, visualCol(s, sp.c1, tabSize) - r.vx1)), U' ');
      t += s.substr(static_cast<std::size_t>(sp.c1), static_cast<std::size_t>(sp.c2 - sp.c1));
    }
    const int used = sp.c1 < sp.c2 ? visualCol(s, sp.c2, tabSize) - r.vx1 : 0;
    if (used < width) t.append(static_cast<std::size_t>(width - used), U' ');
    out.push_back(std::move(t));
  }
  return out;
}

std::u32string columnPlainText(const TextBuffer& b, const ColumnRect& r, int tabSize) {
  std::u32string out;
  bool first = true;
  for (const ColumnSpan& sp : columnSpans(b, r, tabSize)) {
    if (!first) out += U'\n';
    first = false;
    out += b.line(sp.line).substr(static_cast<std::size_t>(sp.c1), static_cast<std::size_t>(sp.c2 - sp.c1));
  }
  return out;
}

std::vector<ColumnInsert> columnPastePlan(const TextBuffer& b, int line, int vx,
                                          const std::vector<std::u32string>& lines, int tabSize) {
  std::vector<ColumnInsert> plan;
  if (lines.empty()) return plan;
  line = std::clamp(line, 0, b.lineCount() - 1);
  vx = std::max(0, vx);
  const int n = static_cast<int>(lines.size());
  const int missing = line + n - b.lineCount();
  if (missing > 0) plan.push_back({b.endPos(), std::u32string(static_cast<std::size_t>(missing), U'\n')});

  static const std::u32string kEmpty;
  for (int i = 0; i < n; ++i) {
    const int l = line + i;
    const std::u32string& s = l < b.lineCount() ? b.line(l) : kEmpty;
    const int len = static_cast<int>(s.size());
    const int vlen = visualCol(s, len, tabSize);
    std::u32string text;
    int col;
    if (vlen < vx) {
      text.assign(static_cast<std::size_t>(vx - vlen), U' ');
      text += lines[static_cast<std::size_t>(i)];
      col = len;
    } else {
      text = lines[static_cast<std::size_t>(i)];
      col = colAtOrAfterVisual(s, vx, tabSize);
    }
    if (col == len) {
      while (!text.empty() && text.back() == U' ') text.pop_back();  // nothing after it
    }
    if (!text.empty()) plan.push_back({{l, col}, std::move(text)});
  }
  return plan;
}
