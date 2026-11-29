#include "tv/dialog.h"

#include <algorithm>

namespace tv {

namespace {

char32_t upper(char32_t c) { return (c >= U'a' && c <= U'z') ? c - 32 : c; }

}  // namespace

// --- Label, StaticText ---

Label::Label(Rect rr, std::u32string t, Control* l) : text(std::move(t)), link(l) { r = rr; }

void Label::draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool) {
  // Turbo Vision lights a label up while its control has the focus.
  const bool lit = link && owner && owner->focused() == link;
  const Attr normal = lit ? Attr{t.dlgTitle.fg, t.dlgText.bg} : t.dlgText;
  sb.hotText(abs.x, abs.y, text, normal, t.dlgHot, abs.w);
}

bool Label::hotkey(char32_t c) {
  if (!link || hotKeyOf(text) != c) return false;
  owner->focus(link);
  return true;
}

StaticText::StaticText(Rect rr, std::u32string t) : text(std::move(t)) { r = rr; }

void StaticText::draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool) {
  int y = abs.y;
  std::size_t start = 0;
  while (start <= text.size() && y < abs.bottom()) {
    std::size_t nl = text.find(U'\n', start);
    if (nl == std::u32string::npos) nl = text.size();
    sb.text(abs.x, y++, std::u32string_view(text).substr(start, nl - start), t.dlgText, abs.w);
    start = nl + 1;
  }
}

// --- InputField ---

InputField::InputField(Rect rr, std::u32string t) {
  r = rr;
  line.set(std::move(t));
}

void InputField::draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) {
  line.draw(sb, abs.x, abs.y, abs.w, t, focused);
}

bool InputField::key(const KeyEvent& k) {
  if (k.code == kEnter || k.code == kTab || k.code == kEscape) return false;
  return line.key(k);
}

bool InputField::paste(std::u32string_view s) {
  line.paste(s);
  return true;
}

bool InputField::mouse(const MouseEvent& m, int rx, int) {
  if (m.kind == MouseKind::Down && m.button == 1) {
    line.click(rx);
    if (m.clicks >= 2) line.selAll = !line.text.empty();
    return true;
  }
  return false;
}

bool InputField::cursor(Rect abs, int& x, int& y) const {
  x = line.cursorX(abs.x);
  y = abs.y;
  return true;
}

// --- Button ---

Button::Button(int x, int y, std::u32string l, int res, bool def) : label(std::move(l)), result(res), isDefault(def) {
  r = {x, y, buttonWidth(label) - 1, 1};
}

void Button::draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) {
  drawButton(sb, abs.x, abs.y, label, focused, t);
}

void Button::press() {
  if (onPress) {
    onPress();
  } else if (owner) {
    owner->close(result);
  }
}

bool Button::key(const KeyEvent& k) {
  if (k.code == kEnter || k.ch == U' ') {
    press();
    return true;
  }
  return false;
}

bool Button::mouse(const MouseEvent& m, int, int) {
  if (m.kind == MouseKind::Down && m.button == 1) {
    press();
    return true;
  }
  return false;
}

bool Button::hotkey(char32_t c) {
  if (hotKeyOf(label) != c) return false;
  press();
  return true;
}

// --- CheckBoxes ---

CheckBoxes::CheckBoxes(Rect rr, std::vector<std::u32string> it) : items(std::move(it)), values(items.size(), false) {
  r = rr;
}

void CheckBoxes::draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) {
  sb.fill(abs, U' ', t.cluster);
  for (int i = 0; i < static_cast<int>(items.size()) && i < abs.h; ++i) {
    const bool here = focused && i == cur;
    const Attr a = here ? t.clusterFocus : t.cluster;
    const Attr hot{t.clusterHot.fg, a.bg};
    sb.fill({abs.x, abs.y + i, abs.w, 1}, U' ', a);
    sb.text(abs.x + 1, abs.y + i, values[static_cast<std::size_t>(i)] ? U"[X]" : U"[ ]", a);
    sb.hotText(abs.x + 5, abs.y + i, items[static_cast<std::size_t>(i)], a, hot, abs.w - 5);
  }
}

bool CheckBoxes::key(const KeyEvent& k) {
  const int n = static_cast<int>(items.size());
  if (k.code == kUp) {
    cur = (cur + n - 1) % n;
    return true;
  }
  if (k.code == kDown) {
    cur = (cur + 1) % n;
    return true;
  }
  if (k.ch == U' ') {
    values[static_cast<std::size_t>(cur)] = !values[static_cast<std::size_t>(cur)];
    return true;
  }
  return false;
}

bool CheckBoxes::mouse(const MouseEvent& m, int, int ry) {
  if (m.kind == MouseKind::Down && m.button == 1 && ry >= 0 && ry < static_cast<int>(items.size())) {
    cur = ry;
    values[static_cast<std::size_t>(cur)] = !values[static_cast<std::size_t>(cur)];
    return true;
  }
  return false;
}

bool CheckBoxes::hotkey(char32_t c) {
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (hotKeyOf(items[i]) == c) {
      cur = static_cast<int>(i);
      values[i] = !values[i];
      owner->focus(this);
      return true;
    }
  }
  return false;
}

// --- RadioButtons ---

RadioButtons::RadioButtons(Rect rr, std::vector<std::u32string> it, int v) : items(std::move(it)), value(v), cur(v) {
  r = rr;
}

void RadioButtons::draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) {
  sb.fill(abs, U' ', t.cluster);
  for (int i = 0; i < static_cast<int>(items.size()) && i < abs.h; ++i) {
    const bool here = focused && i == cur;
    const Attr a = here ? t.clusterFocus : t.cluster;
    const Attr hot{t.clusterHot.fg, a.bg};
    sb.fill({abs.x, abs.y + i, abs.w, 1}, U' ', a);
    sb.text(abs.x + 1, abs.y + i, i == value ? U"(•)" : U"( )", a);
    sb.hotText(abs.x + 5, abs.y + i, items[static_cast<std::size_t>(i)], a, hot, abs.w - 5);
  }
}

bool RadioButtons::key(const KeyEvent& k) {
  const int n = static_cast<int>(items.size());
  if (k.code == kUp || k.code == kLeft) {
    value = cur = (cur + n - 1) % n;
    return true;
  }
  if (k.code == kDown || k.code == kRight) {
    value = cur = (cur + 1) % n;
    return true;
  }
  if (k.ch == U' ') {
    value = cur;
    return true;
  }
  return false;
}

bool RadioButtons::mouse(const MouseEvent& m, int, int ry) {
  if (m.kind == MouseKind::Down && m.button == 1 && ry >= 0 && ry < static_cast<int>(items.size())) {
    value = cur = ry;
    return true;
  }
  return false;
}

bool RadioButtons::hotkey(char32_t c) {
  for (std::size_t i = 0; i < items.size(); ++i) {
    if (hotKeyOf(items[i]) == c) {
      value = cur = static_cast<int>(i);
      owner->focus(this);
      return true;
    }
  }
  return false;
}

// --- ListBox ---

ListBox::ListBox(Rect rr) { r = rr; }

void ListBox::setItems(std::vector<std::u32string> items, std::vector<bool> special) {
  items_ = std::move(items);
  special_ = std::move(special);
  special_.resize(items_.size(), false);
  cur_ = top_ = 0;
}

void ListBox::setCur(int i) {
  if (items_.empty()) {
    cur_ = top_ = 0;
    return;
  }
  cur_ = std::clamp(i, 0, count() - 1);
  if (cur_ < top_) top_ = cur_;
  if (cur_ >= top_ + r.h) top_ = cur_ - r.h + 1;
  top_ = std::clamp(top_, 0, std::max(0, count() - r.h));
}

void ListBox::moveTo(int i) {
  const int before = cur_;
  setCur(i);
  if (cur_ != before && onChange) onChange();
}

void ListBox::draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) {
  sb.fill(abs, U' ', t.list);
  const bool bar = hasScrollBar();
  const int textW = abs.w - (bar ? 1 : 0);
  for (int row = 0; row < abs.h; ++row) {
    const int i = top_ + row;
    if (i >= count()) break;
    Attr a = special_[static_cast<std::size_t>(i)] ? t.listDir : t.list;
    if (i == cur_) a = focused ? t.listCursor : t.listCursorDim;
    sb.fill({abs.x, abs.y + row, textW, 1}, U' ', a);
    sb.text(abs.x + 1, abs.y + row, items_[static_cast<std::size_t>(i)], a, textW - 1);
  }
  if (bar) drawVScrollBar(sb, abs.right() - 1, abs.y, abs.h, cur_, count() - 1, t);
}

bool ListBox::key(const KeyEvent& k) {
  const int page = std::max(1, r.h - 1);
  switch (k.code) {
    case kUp: moveTo(cur_ - 1); return true;
    case kDown: moveTo(cur_ + 1); return true;
    case kPgUp: moveTo(cur_ - page); return true;
    case kPgDn: moveTo(cur_ + page); return true;
    case kHome: moveTo(0); return true;
    case kEnd: moveTo(count() - 1); return true;
    case kEnter:
      if (onActivate && !items_.empty()) {
        onActivate();
        return true;
      }
      return false;
    default:
      break;
  }
  if (k.ch && k.ch != U' ' && !(k.mods & (ModCtrl | ModAlt))) {
    // Jump to the next item starting with this letter, wrapping round.
    const char32_t c = upper(k.ch);
    for (int step = 1; step <= count(); ++step) {
      const int i = (cur_ + step) % count();
      const std::u32string& s = items_[static_cast<std::size_t>(i)];
      if (!s.empty() && upper(s[0]) == c) {
        moveTo(i);
        break;
      }
    }
    return true;
  }
  return false;
}

bool ListBox::mouse(const MouseEvent& m, int rx, int ry) {
  if (m.kind == MouseKind::Wheel) {
    top_ = std::clamp(top_ + m.wheel * 3, 0, std::max(0, count() - r.h));
    return true;
  }
  if (hasScrollBar() && rx == r.w - 1 && m.kind == MouseKind::Down) {
    if (ry == 0) moveTo(cur_ - 1);
    else if (ry == r.h - 1) moveTo(cur_ + 1);
    else moveTo(ry < r.h / 2 ? cur_ - (r.h - 1) : cur_ + (r.h - 1));
    return true;
  }
  if (m.kind == MouseKind::Down && m.button == 1) {
    const int i = top_ + ry;
    if (ry >= 0 && i < count()) {
      moveTo(i);
      if (m.clicks == 2 && onActivate) onActivate();
    }
    return true;
  }
  if (m.kind == MouseKind::Move && (m.buttons & 1)) {
    moveTo(top_ + std::clamp(ry, -1, r.h));
    return true;
  }
  return false;
}

// --- Dialog ---

Dialog::Dialog(const Theme& t, std::u32string title, int w, int h) : theme(t), title_(std::move(title)), w_(w), h_(h) {}

void Dialog::focus(Control* c) {
  for (std::size_t i = 0; i < controls_.size(); ++i) {
    if (controls_[i].get() == c && c->focusable()) focus_ = static_cast<int>(i);
  }
}

Control* Dialog::focused() const {
  return focus_ >= 0 ? controls_[static_cast<std::size_t>(focus_)].get() : nullptr;
}

void Dialog::close(int r) {
  result = r;
  done = true;
}

void Dialog::layout(int screenW, int screenH) {
  const int w = std::min(w_, screenW);
  const int h = std::min(h_, screenH);
  bounds = {(screenW - w) / 2, std::max(0, (screenH - h) / 2 - 1), w, h};
}

void Dialog::draw(ScreenBuffer& sb) {
  drawDialogBox(sb, bounds, title_, theme);
  const Control* f = focused();
  for (const auto& c : controls_) c->draw(sb, absRect(*c), theme, c.get() == f);
}

bool Dialog::cursor(int& x, int& y, bool& block) const {
  const Control* f = focused();
  if (!f || !f->cursor(absRect(*f), x, y)) return false;
  block = false;
  return true;
}

std::u32string Dialog::statusHint() const {
  const Control* f = focused();
  if (f && !f->hint.empty()) return f->hint;
  return U" ~Tab~ Next field  ~Enter~ OK  ~Esc~ Cancel";
}

void Dialog::cycleFocus(int dir) {
  const int n = static_cast<int>(controls_.size());
  int i = focus_;
  for (int tries = 0; tries < n; ++tries) {
    i = (i + dir + n) % n;
    if (controls_[static_cast<std::size_t>(i)]->focusable()) {
      focus_ = i;
      return;
    }
  }
}

Control* Dialog::controlAt(int x, int y) const {
  for (auto it = controls_.rbegin(); it != controls_.rend(); ++it) {
    if (absRect(**it).contains(x, y)) return it->get();
  }
  return nullptr;
}

bool Dialog::handleEvent(const Event& e) {
  if (e.type == EventType::Paste) {
    if (Control* f = focused()) f->paste(e.text);
    return true;
  }
  if (e.type == EventType::Key) {
    const KeyEvent& k = e.key;
    if (k.code == kEscape) {
      close(kCancel);
      return true;
    }
    if (k.code == kTab && !(k.mods & (ModCtrl | ModAlt))) {
      cycleFocus((k.mods & ModShift) ? -1 : 1);
      return true;
    }
    Control* f = focused();
    const char32_t c = letterOf(k);
    // Alt+letter is always a hot key; a plain letter is one unless the
    // focused control wants it as text.
    if (c && (k.mods & ModAlt)) {
      for (const auto& ctl : controls_) {
        if (ctl->hotkey(c)) return true;
      }
      return true;
    }
    if (f && f->key(k)) return true;
    if (c && !(f && f->takesText())) {
      for (const auto& ctl : controls_) {
        if (ctl->hotkey(c)) {
          if (ctl->focusable() && !done) focus(ctl.get());
          return true;
        }
      }
    }
    if (k.code == kEnter) {
      for (const auto& ctl : controls_) {
        if (auto* b = dynamic_cast<Button*>(ctl.get()); b && b->isDefault) {
          b->press();
          return true;
        }
      }
      close(kOk);
    }
    return true;  // modal: everything else is swallowed
  }
  if (e.type == EventType::Mouse) {
    const MouseEvent& m = e.mouse;
    if (capture_ && (m.kind == MouseKind::Move || m.kind == MouseKind::Up)) {
      const Rect a = absRect(*capture_);
      capture_->mouse(m, m.x - a.x, m.y - a.y);
      if (m.kind == MouseKind::Up) capture_ = nullptr;
      return true;
    }
    if (m.kind == MouseKind::Down && m.button == 1 && isCloseBox(bounds, m.x, m.y)) {
      close(kCancel);
      return true;
    }
    if (m.kind == MouseKind::Down || m.kind == MouseKind::Wheel) {
      if (Control* c = controlAt(m.x, m.y)) {
        if (m.kind == MouseKind::Down && c->focusable()) focus(c);
        const Rect a = absRect(*c);
        if (c->mouse(m, m.x - a.x, m.y - a.y) && m.kind == MouseKind::Down && !done) capture_ = c;
      }
    }
  }
  return true;
}

}  // namespace tv
