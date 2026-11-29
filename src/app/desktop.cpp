#include "app/desktop.h"

#include <algorithm>

#include "tv/layout.h"

EditWindow* Desktop::add(std::shared_ptr<Document> doc, const tv::Theme* theme) {
  auto w = std::make_unique<EditWindow>();
  w->doc = std::move(doc);
  w->view = std::make_unique<EditorView>(w->doc.get(), theme);

  tv::Rect r = area;
  if (!wins.empty()) {
    int k = 1 + static_cast<int>(wins.size() - 1) % 8;
    if (area.w - k < tv::kMinWinW || area.h - k < tv::kMinWinH) k = 0;
    r = {area.x + k, area.y + k, area.w - k, area.h - k};
  }
  w->view->bounds = r;
  w->restore = r;

  int number = 0;
  for (int n = 1; n <= 9 && number == 0; ++n) {
    if (!byNumber(n)) number = n;
  }
  w->view->windowNumber = number;

  wins.push_back(std::move(w));
  updateFlags();
  return wins.back().get();
}

void Desktop::remove(EditWindow* w) {
  std::erase_if(wins, [w](const std::unique_ptr<EditWindow>& p) { return p.get() == w; });
  drag_ = Drag::None;
  editorCapture_ = false;
  updateFlags();
}

void Desktop::activate(EditWindow* w) {
  auto it = std::find_if(wins.begin(), wins.end(), [w](const auto& p) { return p.get() == w; });
  if (it == wins.end()) return;
  std::rotate(it, it + 1, wins.end());
  updateFlags();
}

void Desktop::next() {
  if (wins.size() < 2) return;
  std::rotate(wins.begin(), wins.end() - 1, wins.end());
  updateFlags();
}

void Desktop::prev() {
  if (wins.size() < 2) return;
  std::rotate(wins.begin(), wins.begin() + 1, wins.end());
  updateFlags();
}

EditWindow* Desktop::byNumber(int n) const {
  for (const auto& w : wins) {
    if (w->view->windowNumber == n) return w.get();
  }
  return nullptr;
}

int Desktop::viewsOf(const Document* d) const {
  int n = 0;
  for (const auto& w : wins) n += w->doc.get() == d;
  return n;
}

void Desktop::updateFlags() {
  // Windows showing the same file are numbered :1, :2... in window order.
  auto order = [this](std::size_t i) {
    const int n = wins[i]->view->windowNumber;
    return n ? n : 100 + static_cast<int>(i);
  };
  for (std::size_t i = 0; i < wins.size(); ++i) {
    EditorView& v = *wins[i]->view;
    v.active = wins[i].get() == active();
    int same = 0, rank = 1;
    for (std::size_t j = 0; j < wins.size(); ++j) {
      if (wins[j]->doc != wins[i]->doc) continue;
      ++same;
      if (order(j) < order(i)) ++rank;
    }
    v.viewNumber = same > 1 ? rank : 0;
  }
}

bool Desktop::autoScrolling() const { return editorCapture_ && active() && active()->view->dragOutside(); }

void Desktop::dragTick() {
  if (autoScrolling()) active()->view->dragTick();
}

void Desktop::setBounds(EditWindow* w, tv::Rect r) {
  r.w = std::max(r.w, std::min(tv::kMinWinW, area.w));
  r.h = std::max(r.h, std::min(tv::kMinWinH, area.h));
  w->view->bounds = r;
  w->view->zoomed = false;
  w->view->scrollToCursor();
}

void Desktop::zoom(EditWindow* w) {
  if (w->view->zoomed) {
    setBounds(w, tv::fitToArea(w->restore, area, area));
  } else {
    w->restore = w->view->bounds;
    w->view->bounds = area;
    w->view->zoomed = true;
    w->view->scrollToCursor();
  }
}

void Desktop::tile() {
  // Tiles go to the windows in number order, so the layout is predictable.
  std::vector<EditWindow*> order;
  for (const auto& w : wins) order.push_back(w.get());
  std::stable_sort(order.begin(), order.end(), [](EditWindow* a, EditWindow* b) {
    const int na = a->view->windowNumber ? a->view->windowNumber : 100;
    const int nb = b->view->windowNumber ? b->view->windowNumber : 100;
    return na < nb;
  });
  const auto rects = tv::tileRects(area, static_cast<int>(order.size()));
  for (std::size_t i = 0; i < rects.size(); ++i) setBounds(order[i], rects[i]);
}

void Desktop::cascade() {
  const auto rects = tv::cascadeRects(area, static_cast<int>(wins.size()));
  for (std::size_t i = 0; i < rects.size(); ++i) setBounds(wins[i].get(), rects[i]);
}

void Desktop::setArea(tv::Rect r) {
  const tv::Rect old = area;
  area = r;
  if (old.empty()) return;
  for (const auto& w : wins) {
    if (w->view->zoomed) {
      w->view->bounds = area;
      w->restore = tv::fitToArea(w->restore, old, area);
    } else {
      w->view->bounds = tv::fitToArea(w->view->bounds, old, area);
    }
    w->view->scrollToCursor();
  }
}

void Desktop::draw(tv::ScreenBuffer& sb, const tv::Theme& t) {
  sb.fill(area, t.desktopChar, t.desktop);
  const tv::Rect saved = sb.clip();
  sb.setClip(area.intersect(saved));
  for (const auto& w : wins) {
    w->view->draw(sb);
    sb.shadow(w->view->bounds, t.shadow);
  }
  sb.setClip(saved);
}

Desktop::MouseResult Desktop::mouse(const tv::MouseEvent& m) {
  MouseResult res;
  tv::Event ev;
  ev.type = tv::EventType::Mouse;
  ev.mouse = m;

  // A frame drag in progress follows the mouse until the button comes up.
  if (drag_ != Drag::None) {
    res.used = true;
    EditWindow* w = active();
    if (!w) {
      drag_ = Drag::None;
      return res;
    }
    tv::Rect b = w->view->bounds;
    if (m.kind == tv::MouseKind::Move) {
      if (drag_ == Drag::Move) {
        b.x = m.x - dragDx_;
        b.y = m.y - dragDy_;
        w->view->bounds = tv::clampMove(b, area);
      } else {
        b.w = std::max(tv::kMinWinW, std::min(m.x, area.right() - 1) - b.x + 1);
        b.h = std::max(tv::kMinWinH, std::min(m.y, area.bottom() - 1) - b.y + 1);
        w->view->bounds = b;
      }
      w->view->zoomed = false;
      w->view->scrollToCursor();
    }
    if (m.kind == tv::MouseKind::Up) {
      drag_ = Drag::None;
      w->view->dragging = false;
    }
    return res;
  }

  // A text selection drag: the editor gets the mouse wherever it goes.
  if (editorCapture_ && (m.kind == tv::MouseKind::Move || m.kind == tv::MouseKind::Up)) {
    if (EditWindow* w = active()) w->view->handleEvent(ev);
    if (m.kind == tv::MouseKind::Up) editorCapture_ = false;
    res.used = true;
    return res;
  }

  EditWindow* hit = nullptr;
  for (auto it = wins.rbegin(); it != wins.rend(); ++it) {
    if ((*it)->view->bounds.contains(m.x, m.y)) {
      hit = it->get();
      break;
    }
  }
  if (!hit) return res;
  res.used = true;

  if (m.kind == tv::MouseKind::Wheel) {
    hit->view->handleEvent(ev);  // scrolls the window under the pointer, active or not
    return res;
  }
  if (m.kind != tv::MouseKind::Down || m.button != 1) return res;

  const bool wasActive = hit == active();
  if (!wasActive) activate(hit);
  const tv::Rect b = hit->view->bounds;

  if (m.y == b.y) {
    if (wasActive && m.x >= b.x + 2 && m.x <= b.x + 4) {
      res.close = hit;
      return res;
    }
    if ((wasActive && m.x >= b.right() - 5 && m.x <= b.right() - 3) || m.clicks == 2) {
      zoom(hit);
      return res;
    }
    drag_ = Drag::Move;
    dragDx_ = m.x - b.x;
    dragDy_ = m.y - b.y;
    hit->view->dragging = true;
    return res;
  }
  if (m.y == b.bottom() - 1 && m.x == b.right() - 1) {
    drag_ = Drag::Resize;
    hit->view->dragging = true;
    return res;
  }
  if (hit->view->handleEvent(ev)) editorCapture_ = true;
  return res;
}
