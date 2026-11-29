#include "tv/layout.h"

#include <algorithm>
#include <cmath>

namespace tv {

std::vector<Rect> tileRects(Rect area, int n) {
  std::vector<Rect> out;
  if (n <= 0 || area.empty()) return out;

  // Pick the column count whose tiles come closest to 3:1.
  int bestCols = 1;
  double bestScore = 1e9;
  for (int cols = 1; cols <= n; ++cols) {
    const int rows = (n + cols - 1) / cols;
    if (area.w / cols < 1 || area.h / rows < 1) break;
    const double aspect = (static_cast<double>(area.w) / cols) / (static_cast<double>(area.h) / rows);
    const double score = std::fabs(std::log(aspect / 3.0)) + 0.15 * (cols * rows - n);
    if (score < bestScore) {
      bestScore = score;
      bestCols = cols;
    }
  }
  const int cols = bestCols;

  // Spread the windows over the columns; the rightmost columns take the
  // extra ones, so the leftmost (first) windows are the tallest.
  const int base = n / cols;
  const int extra = n % cols;
  for (int c = 0; c < cols; ++c) {
    const int x0 = area.x + area.w * c / cols;
    const int x1 = area.x + area.w * (c + 1) / cols;
    const int rows = base + (c >= cols - extra ? 1 : 0);
    for (int r = 0; r < rows; ++r) {
      const int y0 = area.y + area.h * r / rows;
      const int y1 = area.y + area.h * (r + 1) / rows;
      out.push_back({x0, y0, x1 - x0, y1 - y0});
    }
  }
  return out;
}

std::vector<Rect> cascadeRects(Rect area, int n) {
  std::vector<Rect> out;
  if (n <= 0 || area.empty()) return out;
  // Step one cell per window while the front window can keep a usable size.
  const int maxStep = std::max(0, std::min(area.w - kMinWinW, area.h - kMinWinH));
  const int steps = std::min(n - 1, maxStep);
  for (int i = 0; i < n; ++i) {
    const int k = n > 1 ? i * steps / (n - 1) : 0;
    out.push_back({area.x + k, area.y + k, area.w - k, area.h - k});
  }
  return out;
}

Rect fitToArea(Rect r, Rect oldArea, Rect newArea) {
  if (r.x == oldArea.x && r.y == oldArea.y && r.w == oldArea.w && r.h == oldArea.h) return newArea;
  r.w = std::clamp(r.w, std::min(kMinWinW, newArea.w), std::max(1, newArea.w));
  r.h = std::clamp(r.h, std::min(kMinWinH, newArea.h), std::max(1, newArea.h));
  if (r.right() > newArea.right()) r.x = newArea.right() - r.w;
  if (r.bottom() > newArea.bottom()) r.y = newArea.bottom() - r.h;
  r.x = std::max(r.x, newArea.x);
  r.y = std::max(r.y, newArea.y);
  return r;
}

Rect clampMove(Rect r, Rect area) {
  const int keep = std::min(6, r.w);
  r.y = std::clamp(r.y, area.y, std::max(area.y, area.bottom() - 1));
  r.x = std::clamp(r.x, area.x - r.w + keep, std::max(area.x, area.right() - keep));
  return r;
}

}  // namespace tv
