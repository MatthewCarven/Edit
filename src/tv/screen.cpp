#include "tv/screen.h"

#include <algorithm>

#include "util/utf.h"

namespace tv {

Rect Rect::intersect(const Rect& o) const {
  const int x0 = std::max(x, o.x);
  const int y0 = std::max(y, o.y);
  const int x1 = std::min(right(), o.right());
  const int y1 = std::min(bottom(), o.bottom());
  return {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
}

void ScreenBuffer::resize(int w, int h) {
  w = std::max(0, w);
  h = std::max(0, h);
  if (w != w_ || h != h_) {
    w_ = w;
    h_ = h;
    cells_.assign(static_cast<std::size_t>(w_) * h_, Cell{});
  }
  resetClip();
}

void ScreenBuffer::setClip(Rect r) { clip_ = r.intersect({0, 0, w_, h_}); }

void ScreenBuffer::breakWide(int x, int y) {
  if (cell(x, y).ch == 0) {
    if (x > 0) cell(x - 1, y).ch = U' ';  // the left half loses its right half
  } else if (x + 1 < w_ && cell(x + 1, y).ch == 0) {
    cell(x + 1, y).ch = U' ';  // a wide char here: its right half goes
  }
}

void ScreenBuffer::put(int x, int y, char32_t ch, Attr a) {
  if (!visible(x, y)) return;
  if (ch == 0) ch = U'·';  // a NUL in the text: 0 marks a wide char's right half here
  breakWide(x, y);
  Cell& c = cell(x, y);
  c.fg = a.fg;
  c.bg = a.bg;
  if (utf::charWidth(ch) == 2) {
    if (!visible(x + 1, y)) {
      c.ch = U' ';  // half a wide character can't be shown
      return;
    }
    breakWide(x + 1, y);
    c.ch = ch;
    cell(x + 1, y) = Cell{0, a.fg, a.bg};
    return;
  }
  c.ch = ch;
}

void ScreenBuffer::setAttr(int x, int y, Attr a) {
  if (!visible(x, y)) return;
  Cell& c = cells_[static_cast<std::size_t>(y) * w_ + x];
  c.fg = a.fg;
  c.bg = a.bg;
}

void ScreenBuffer::fill(Rect r, char32_t ch, Attr a) {
  const Rect rr = r.intersect(clip_);
  if (ch == 0 || utf::charWidth(ch) == 2) ch = U' ';  // fills are one cell per character
  for (int y = rr.y; y < rr.bottom(); ++y) {
    if (rr.empty()) break;
    breakWide(rr.x, y);
    breakWide(rr.right() - 1, y);
    for (int x = rr.x; x < rr.right(); ++x) {
      Cell& c = cells_[static_cast<std::size_t>(y) * w_ + x];
      c.ch = ch;
      c.fg = a.fg;
      c.bg = a.bg;
    }
  }
}

int ScreenBuffer::text(int x, int y, std::u32string_view s, Attr a, int maxW) {
  int n = 0;
  for (char32_t ch : s) {
    const int cw = utf::charWidth(ch);
    if (n + cw > maxW) break;
    put(x + n, y, ch, a);
    n += cw;
  }
  return n;
}

int ScreenBuffer::hotText(int x, int y, std::u32string_view s, Attr normal, Attr hot, int maxW) {
  bool on = false;
  int n = 0;
  for (char32_t ch : s) {
    if (ch == U'~') {
      on = !on;
      continue;
    }
    const int cw = utf::charWidth(ch);
    if (n + cw > maxW) break;
    put(x + n, y, ch, on ? hot : normal);
    n += cw;
  }
  return n;
}

void ScreenBuffer::frame(Rect r, Attr a, bool dbl) {
  if (r.w < 2 || r.h < 2) return;
  const char32_t* c = dbl ? U"╔╗╚╝═║" : U"┌┐└┘─│";
  put(r.x, r.y, c[0], a);
  put(r.right() - 1, r.y, c[1], a);
  put(r.x, r.bottom() - 1, c[2], a);
  put(r.right() - 1, r.bottom() - 1, c[3], a);
  for (int x = r.x + 1; x < r.right() - 1; ++x) {
    put(x, r.y, c[4], a);
    put(x, r.bottom() - 1, c[4], a);
  }
  for (int y = r.y + 1; y < r.bottom() - 1; ++y) {
    put(r.x, y, c[5], a);
    put(r.right() - 1, y, c[5], a);
  }
}

void ScreenBuffer::shadow(Rect r, Attr a) {
  for (int y = r.y + 1; y <= r.bottom(); ++y) {
    setAttr(r.right(), y, a);
    setAttr(r.right() + 1, y, a);
  }
  for (int x = r.x + 2; x < r.right(); ++x) setAttr(x, r.bottom(), a);
}

int hotTextWidth(std::u32string_view s) {
  int w = 0;
  for (char32_t c : s) w += c == U'~' ? 0 : utf::charWidth(c);
  return w;
}

char32_t hotKeyOf(std::u32string_view label) {
  const std::size_t t = label.find(U'~');
  if (t == std::u32string_view::npos || t + 1 >= label.size()) return 0;
  char32_t c = label[t + 1];
  if (c >= U'a' && c <= U'z') c -= 32;
  return c;
}

}  // namespace tv
