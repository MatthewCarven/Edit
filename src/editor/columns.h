#pragma once
// Screen columns and column blocks. A "visual column" counts cells on screen:
// a tab reaches the next tab stop and a wide character (CJK, emoji) takes
// two. A column block is a rectangle of cells across several lines. Pure
// functions on the text, unit-tested.

#include <string>
#include <vector>

#include "editor/text_buffer.h"

// Cells the character c takes when drawn starting at cell vx.
int charCells(char32_t c, int vx, int tabSize);
// Cells taken by s[0, col).
int visualCol(const std::u32string& s, int col, int tabSize);
// The character covering cell vx; the line's length if vx is past its end.
int colAtVisual(const std::u32string& s, int vx, int tabSize);
// The first character that starts at or after cell vx.
int colAtOrAfterVisual(const std::u32string& s, int vx, int tabSize);

// Lines line1..line2 (inclusive), cells [vx1, vx2). A character belongs to
// the block if it starts inside it.
struct ColumnRect {
  int line1 = 0, line2 = 0;
  int vx1 = 0, vx2 = 0;
};

struct ColumnSpan {
  int line, c1, c2;  // characters [c1, c2) of the line
};
std::vector<ColumnSpan> columnSpans(const TextBuffer& b, const ColumnRect& r, int tabSize);

// The block as one string per line, padded with spaces to the block's width
// so it keeps its shape when pasted (the internal clipboard).
std::vector<std::u32string> columnCopy(const TextBuffer& b, const ColumnRect& r, int tabSize);
// The block as plain text for other programs: each line's characters, no
// padding, lines joined with '\n'.
std::u32string columnPlainText(const TextBuffer& b, const ColumnRect& r, int tabSize);

// Pasting a column at cell vx of `line`: the inserts that do it, applied in
// order. Line i of the block goes into line + i at cell vx; short lines are
// padded with spaces out to vx, lines missing at the end of the file are
// added, and no trailing spaces are left at the end of a line.
struct ColumnInsert {
  Pos at;
  std::u32string text;
};
std::vector<ColumnInsert> columnPastePlan(const TextBuffer& b, int line, int vx,
                                          const std::vector<std::u32string>& lines, int tabSize);
