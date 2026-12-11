#pragma once
// The menu bar and its drop-down menus, as in Turbo Vision. Menus only hand
// back a command number; the application decides what it does.

#include <string>
#include <vector>

#include "tv/theme.h"
#include "tv/view.h"

namespace tv {

struct MenuItem {
  std::u32string label;  // "~N~ew"; an empty label is a separator line
  std::u32string key;    // shown on the right: "Ctrl+N"
  int command = 0;
  std::u32string help;   // status line text while the item is highlighted
  bool enabled = true;
};

struct Menu {
  std::u32string title;  // "~F~ile"
  std::vector<MenuItem> items;
};

class MenuBar {
 public:
  std::vector<Menu> menus;

  // Draws the bar across row 0; `selected` highlights one title.
  void draw(ScreenBuffer& sb, int width, const Theme& t, int selected = -1);
  int titleAt(int x) const;  // which title is under column x, or -1
  // Where title i starts. Only draw() fills x_, and a too-small screen skips
  // the bar entirely, so answer 0 until then rather than read past the end.
  int titleX(int i) const {
    return i >= 0 && i < static_cast<int>(x_.size()) ? x_[static_cast<std::size_t>(i)] : 0;
  }
  int menuForLetter(char32_t c) const;  // the menu whose hot letter is c, or -1

 private:
  std::vector<int> x_;  // where each title starts, set by draw()
};

// An open menu: runs as a modal view until an item is chosen or it's closed.
class MenuView : public ModalView {
 public:
  // `dropped`: show the menu's items (Alt+F, a click) or just highlight the
  // title on the bar (F10).
  MenuView(MenuBar& bar, const Theme& t, int menu, bool dropped);

  void layout(int screenW, int screenH) override;
  void draw(ScreenBuffer& sb) override;
  bool handleEvent(const Event& e) override;
  std::u32string statusHint() const override;

  int command = 0;  // the chosen item's command; 0 if none
  Event forward;    // a key the menu didn't use, for the application to act on

 private:
  const Menu& menu() const { return bar_.menus[static_cast<std::size_t>(menu_)]; }
  Rect box() const;
  void open(int menu, bool dropped);
  void step(int dir);  // to the next enabled item
  int itemAt(int x, int y) const;
  void choose(int item);

  MenuBar& bar_;
  const Theme& theme_;
  int menu_;
  bool dropped_;
  int item_ = -1;
  int screenW_ = 80, screenH_ = 25;
};

}  // namespace tv
