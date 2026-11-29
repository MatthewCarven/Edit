#pragma once
// The off-screen grid every view draws into. The platform layer diffs it
// against the previous frame and sends only what changed.

#include <climits>
#include <cstdint>
#include <string_view>
#include <vector>

namespace tv {

struct Rect {
  int x = 0;
  int y = 0;
  int w = 0;
  int h = 0;

  int right() const { return x + w; }
  int bottom() const { return y + h; }
  bool empty() const { return w <= 0 || h <= 0; }
  bool contains(int px, int py) const { return px >= x && py >= y && px < right() && py < bottom(); }
  Rect intersect(const Rect& o) const;
};

// Colours are 0xRRGGBB.
struct Attr {
  std::uint32_t fg = 0xAAAAAA;
  std::uint32_t bg = 0x000000;
  friend bool operator==(const Attr&, const Attr&) = default;
};

struct Cell {
  char32_t ch = U' ';
  std::uint32_t fg = 0xAAAAAA;
  std::uint32_t bg = 0x000000;
  friend bool operator==(const Cell&, const Cell&) = default;
};

class ScreenBuffer {
 public:
  void resize(int w, int h);
  int width() const { return w_; }
  int height() const { return h_; }
  const Cell& at(int x, int y) const { return cells_[static_cast<std::size_t>(y) * w_ + x]; }

  void setClip(Rect r);
  void resetClip() { clip_ = {0, 0, w_, h_}; }
  Rect clip() const { return clip_; }

  void put(int x, int y, char32_t ch, Attr a);
  void setAttr(int x, int y, Attr a);  // recolour, keep the character
  void fill(Rect r, char32_t ch, Attr a);
  // Returns the number of columns written.
  int text(int x, int y, std::u32string_view s, Attr a, int maxW = INT_MAX);
  // '~' toggles between `normal` and `hot`, as in Turbo Vision: "~F~ile".
  int hotText(int x, int y, std::u32string_view s, Attr normal, Attr hot, int maxW = INT_MAX);
  void frame(Rect r, Attr a, bool dbl);
  // Recolours the drop shadow to the right of and below r.
  void shadow(Rect r, Attr a);

 private:
  bool visible(int x, int y) const { return clip_.contains(x, y); }

  int w_ = 0;
  int h_ = 0;
  std::vector<Cell> cells_;
  Rect clip_;
};

// Width of a hotText string, not counting the '~' markers.
int hotTextWidth(std::u32string_view s);
// The hot letter of "~F~ile", uppercased; 0 if there isn't one.
char32_t hotKeyOf(std::u32string_view label);

}  // namespace tv
