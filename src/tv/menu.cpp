#include "tv/menu.h"

#include <algorithm>

namespace tv {

// --- MenuBar ---

void MenuBar::draw(ScreenBuffer& sb, int width, const Theme& t, int selected) {
  sb.fill({0, 0, width, 1}, U' ', t.menuBar);
  x_.clear();
  int x = 1;
  for (std::size_t i = 0; i < menus.size(); ++i) {
    x_.push_back(x);
    const std::u32string cell = U" " + menus[i].title + U" ";
    const bool sel = static_cast<int>(i) == selected;
    x += sb.hotText(x, 0, cell, sel ? t.menuSel : t.menuBar, sel ? t.menuSelHot : t.menuBarHot);
  }
  x_.push_back(x);  // end of the last title
}

int MenuBar::titleAt(int x) const {
  for (std::size_t i = 0; i + 1 < x_.size(); ++i) {
    if (x >= x_[i] && x < x_[i + 1]) return static_cast<int>(i);
  }
  return -1;
}

int MenuBar::menuForLetter(char32_t c) const {
  for (std::size_t i = 0; i < menus.size(); ++i) {
    if (c && hotKeyOf(menus[i].title) == c) return static_cast<int>(i);
  }
  return -1;
}

// --- MenuView ---

MenuView::MenuView(MenuBar& bar, const Theme& t, int menu, bool dropped) : bar_(bar), theme_(t), menu_(menu) {
  open(menu, dropped);
}

void MenuView::layout(int screenW, int screenH) {
  screenW_ = screenW;
  screenH_ = screenH;
}

void MenuView::open(int menu, bool dropped) {
  const int n = static_cast<int>(bar_.menus.size());
  menu_ = (menu % n + n) % n;
  dropped_ = dropped;
  item_ = -1;
  step(1);
}

void MenuView::step(int dir) {
  const auto& items = menu().items;
  const int n = static_cast<int>(items.size());
  if (n == 0) return;
  int i = item_;
  for (int tries = 0; tries < n; ++tries) {
    i = i < 0 ? (dir > 0 ? 0 : n - 1) : (i + dir + n) % n;
    if (!items[static_cast<std::size_t>(i)].label.empty()) {
      item_ = i;
      return;
    }
  }
}

Rect MenuView::box() const {
  int labelW = 0, keyW = 0;
  for (const auto& it : menu().items) {
    labelW = std::max(labelW, hotTextWidth(it.label));
    keyW = std::max(keyW, static_cast<int>(it.key.size()));
  }
  const int w = 4 + labelW + (keyW ? 3 + keyW : 0);
  const int h = static_cast<int>(menu().items.size()) + 2;
  int x = bar_.titleX(menu_);
  x = std::max(0, std::min(x, screenW_ - w));
  return {x, 1, w, h};
}

int MenuView::itemAt(int x, int y) const {
  const Rect b = box();
  if (!dropped_ || x <= b.x || x >= b.right() - 1 || y <= b.y || y >= b.bottom() - 1) return -1;
  const int i = y - b.y - 1;
  return menu().items[static_cast<std::size_t>(i)].label.empty() ? -1 : i;
}

void MenuView::choose(int item) {
  if (item < 0) return;
  const MenuItem& it = menu().items[static_cast<std::size_t>(item)];
  if (it.label.empty() || !it.enabled) return;
  command = it.command;
  done = true;
}

void MenuView::draw(ScreenBuffer& sb) {
  const Theme& T = theme_;
  bar_.draw(sb, screenW_, T, menu_);
  if (!dropped_) return;

  const Rect b = box();
  sb.fill(b, U' ', T.menuBar);
  sb.frame(b, T.menuBar, false);
  sb.shadow(b, T.shadow);
  const auto& items = menu().items;
  for (std::size_t i = 0; i < items.size(); ++i) {
    const MenuItem& it = items[i];
    const int y = b.y + 1 + static_cast<int>(i);
    if (it.label.empty()) {
      sb.put(b.x, y, U'├', T.menuBar);
      for (int x = b.x + 1; x < b.right() - 1; ++x) sb.put(x, y, U'─', T.menuBar);
      sb.put(b.right() - 1, y, U'┤', T.menuBar);
      continue;
    }
    const bool sel = static_cast<int>(i) == item_;
    Attr normal = sel ? T.menuSel : T.menuBar;
    Attr hot = sel ? T.menuSelHot : T.menuBarHot;
    if (!it.enabled) normal = hot = sel ? T.menuSelDisabled : T.menuDisabled;
    sb.fill({b.x + 1, y, b.w - 2, 1}, U' ', normal);
    sb.hotText(b.x + 2, y, it.label, normal, hot);
    if (!it.key.empty()) sb.text(b.right() - 2 - static_cast<int>(it.key.size()), y, it.key, normal);
  }
}

std::u32string MenuView::statusHint() const {
  if (dropped_ && item_ >= 0) {
    const MenuItem& it = menu().items[static_cast<std::size_t>(item_)];
    if (!it.enabled) return U" " + it.help + (it.help.empty() ? U"" : U" ") + U"(not available now)";
    return U" " + it.help;
  }
  return U" ~←~ ~→~ Choose a menu  ~↓~ ~Enter~ Open it  ~Esc~ Close";
}

bool MenuView::handleEvent(const Event& e) {
  if (e.type == EventType::Key) {
    const KeyEvent& k = e.key;
    const int nMenus = static_cast<int>(bar_.menus.size());
    switch (k.code) {
      case kEscape:
        if (dropped_) {
          dropped_ = false;
        } else {
          done = true;
        }
        return true;
      case kF10:
        done = true;
        return true;
      case kLeft:
        open(menu_ - 1 + nMenus, dropped_);
        return true;
      case kRight:
        open(menu_ + 1, dropped_);
        return true;
      case kDown:
        if (!dropped_) {
          open(menu_, true);
        } else {
          step(1);
        }
        return true;
      case kUp:
        if (!dropped_) {
          open(menu_, true);
          item_ = -1;
        }
        step(-1);
        return true;
      case kHome:
        item_ = -1;
        step(1);
        return true;
      case kEnd:
        item_ = -1;
        step(-1);
        return true;
      case kEnter:
        if (!dropped_) {
          open(menu_, true);
        } else {
          choose(item_);
        }
        return true;
      default:
        break;
    }
    const char32_t c = letterOf(k);
    if (c && !(k.mods & ModAlt) && dropped_) {
      const auto& items = menu().items;
      for (std::size_t i = 0; i < items.size(); ++i) {
        if (!items[i].label.empty() && hotKeyOf(items[i].label) == c) {
          item_ = static_cast<int>(i);
          choose(item_);
          return true;
        }
      }
      return true;
    }
    if (c) {
      const int m = bar_.menuForLetter(c);
      if (m >= 0) {
        open(m, true);
        return true;
      }
    }
    // Anything else (Alt+X, F1, Ctrl+S...) closes the menu and goes to the app.
    if ((k.mods & (ModAlt | ModCtrl)) || (k.code >= kF1 && k.code <= kF12)) {
      forward = e;
      done = true;
    }
    return true;
  }

  if (e.type == EventType::Mouse) {
    const MouseEvent& m = e.mouse;
    const int title = m.y == 0 ? bar_.titleAt(m.x) : -1;
    if (m.kind == MouseKind::Down && m.button == 1) {
      if (title >= 0) {
        if (title == menu_ && dropped_) {
          done = true;  // a second click on the open menu's title closes it
        } else {
          open(title, true);
        }
        return true;
      }
      if (dropped_ && box().contains(m.x, m.y)) {
        item_ = itemAt(m.x, m.y) >= 0 ? itemAt(m.x, m.y) : item_;
        return true;
      }
      done = true;  // a click anywhere else closes the menu
      return true;
    }
    if (m.kind == MouseKind::Move && (m.buttons & 1)) {
      if (title >= 0 && title != menu_) open(title, true);
      const int i = itemAt(m.x, m.y);
      if (i >= 0) item_ = i;
      return true;
    }
    if (m.kind == MouseKind::Up && m.button == 1) {
      const int i = itemAt(m.x, m.y);
      if (i >= 0) choose(i);
      return true;
    }
  }
  return true;
}

}  // namespace tv
