#pragma once
// Window arrangement on the desktop: Tile, Cascade, and keeping windows on
// screen when the terminal is resized. Pure geometry, unit-tested.

#include <vector>

#include "tv/screen.h"

namespace tv {

constexpr int kMinWinW = 20;
constexpr int kMinWinH = 5;

// n non-overlapping rectangles that cover `area` exactly, in reading order.
// Columns and rows are chosen so each tile is roughly 3:1 (wide), which suits
// lines of text in character cells.
std::vector<Rect> tileRects(Rect area, int n);

// n rectangles stepping one cell down and right, all ending at the bottom
// right of `area`. The last one is the front window.
std::vector<Rect> cascadeRects(Rect area, int n);

// Where a window goes when the desktop changes from `oldArea` to `newArea`:
// one that filled the old desktop fills the new one; others are moved and
// shrunk only as far as needed to stay inside.
Rect fitToArea(Rect r, Rect oldArea, Rect newArea);

// Keeps a window being dragged reachable: the title row stays on the
// desktop and at least a few cells of it stay visible.
Rect clampMove(Rect r, Rect area);

}  // namespace tv
