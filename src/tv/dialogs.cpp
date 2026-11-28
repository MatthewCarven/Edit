#include "tv/dialogs.h"

#include <algorithm>

#include "platform/console.h"

namespace tv {

namespace {

std::vector<std::u32string> wrap(std::u32string_view text, int width) {
  std::vector<std::u32string> out;
  std::size_t start = 0;
  while (start <= text.size()) {
    std::size_t nl = text.find(U'\n', start);
    if (nl == std::u32string_view::npos) nl = text.size();
    std::u32string_view para = text.substr(start, nl - start);
    while (static_cast<int>(para.size()) > width) {
      std::size_t cut = para.rfind(U' ', static_cast<std::size_t>(width));
      if (cut == std::u32string_view::npos || cut == 0) cut = static_cast<std::size_t>(width);
      out.emplace_back(para.substr(0, cut));
      para.remove_prefix(cut);
      while (!para.empty() && para.front() == U' ') para.remove_prefix(1);
    }
    out.emplace_back(para);
    start = nl + 1;
  }
  return out;
}

char32_t hotKeyOf(std::u32string_view label) {
  const std::size_t t = label.find(U'~');
  if (t == std::u32string_view::npos || t + 1 >= label.size()) return 0;
  char32_t c = label[t + 1];
  if (c >= U'a' && c <= U'z') c -= 32;
  return c;
}

// The key's letter, uppercase, whether or not Alt is held.
char32_t pressedLetter(const KeyEvent& k) {
  if (k.mods & ModCtrl) return 0;
  if (k.ch) {
    char32_t c = k.ch;
    if (c >= U'a' && c <= U'z') c -= 32;
    return c;
  }
  if ((k.mods & ModAlt) && k.code >= 'A' && k.code <= 'Z') return k.code;
  return 0;
}

void drawDialogBox(ScreenBuffer& sb, const Rect& r, std::u32string_view title, const Theme& t) {
  sb.fill(r, U' ', t.dlgText);
  sb.frame(r, t.dlgFrame, true);
  drawFrameTitle(sb, r, title, t.dlgTitle);
  sb.put(r.x + 2, r.y, U'[', t.dlgFrame);
  sb.put(r.x + 3, r.y, U'■', t.dlgIcon);
  sb.put(r.x + 4, r.y, U']', t.dlgFrame);
  sb.shadow(r, t.shadow);
}

bool isCloseBox(const Rect& r, int x, int y) { return y == r.y && x >= r.x + 2 && x <= r.x + 4; }

}  // namespace

void drawFrameTitle(ScreenBuffer& sb, const Rect& r, std::u32string_view title, Attr a) {
  if (title.empty() || r.w < 12) return;
  const int maxW = r.w - 12;
  std::u32string t = U" " + std::u32string(title.substr(0, static_cast<std::size_t>(maxW))) + U" ";
  const int x = r.x + (r.w - static_cast<int>(t.size())) / 2;
  sb.text(x, r.y, t, a);
}

void drawVScrollBar(ScreenBuffer& sb, int x, int y, int h, int pos, int max, const Theme& t) {
  if (h < 3) return;
  sb.put(x, y, U'▲', t.scrollBar);
  sb.put(x, y + h - 1, U'▼', t.scrollBar);
  for (int i = 1; i < h - 1; ++i) sb.put(x, y + i, U'▒', t.scrollBar);
  if (h > 3) {
    const int track = h - 3;
    const int thumb = max > 0 ? static_cast<int>(static_cast<long long>(track) * std::clamp(pos, 0, max) / max) : 0;
    sb.put(x, y + 1 + thumb, U'■', t.scrollThumb);
  }
}

void drawHScrollBar(ScreenBuffer& sb, int x, int y, int w, int pos, int max, const Theme& t) {
  if (w < 3) return;
  sb.put(x, y, U'◄', t.scrollBar);
  sb.put(x + w - 1, y, U'►', t.scrollBar);
  for (int i = 1; i < w - 1; ++i) sb.put(x + i, y, U'▒', t.scrollBar);
  if (w > 3) {
    const int track = w - 3;
    const int thumb = max > 0 ? static_cast<int>(static_cast<long long>(track) * std::clamp(pos, 0, max) / max) : 0;
    sb.put(x + 1 + thumb, y, U'■', t.scrollThumb);
  }
}

// --- InputLine ---

void InputLine::set(std::u32string t) {
  text = std::move(t);
  cur = static_cast<int>(text.size());
  scroll = 0;
  selAll = !text.empty();
}

void InputLine::draw(ScreenBuffer& sb, int x, int y, int w, const Theme& t, bool focused) {
  sb.fill({x, y, w, 1}, U' ', t.input);
  const int vis = std::max(1, w - 2);
  if (cur < scroll) scroll = cur;
  if (cur >= scroll + vis) scroll = cur - vis + 1;
  const Attr a = selAll && focused ? t.inputSel : t.input;
  for (int i = 0; i < vis && scroll + i < static_cast<int>(text.size()); ++i) {
    sb.put(x + 1 + i, y, text[static_cast<std::size_t>(scroll + i)], a);
  }
  if (scroll > 0) sb.put(x, y, U'◄', t.inputArrow);
  if (static_cast<int>(text.size()) - scroll > vis) sb.put(x + w - 1, y, U'►', t.inputArrow);
}

bool InputLine::key(const KeyEvent& k) {
  const int len = static_cast<int>(text.size());
  const bool ctrl = k.mods & ModCtrl;
  auto clearIfSelected = [&] {
    if (selAll) {
      text.clear();
      cur = 0;
      selAll = false;
      return true;
    }
    return false;
  };
  switch (k.code) {
    case kLeft:
      selAll = false;
      if (cur > 0) --cur;
      return true;
    case kRight:
      selAll = false;
      if (cur < len) ++cur;
      return true;
    case kHome:
      selAll = false;
      cur = 0;
      return true;
    case kEnd:
      selAll = false;
      cur = len;
      return true;
    case kBackspace:
      if (!clearIfSelected() && cur > 0) {
        text.erase(static_cast<std::size_t>(cur - 1), 1);
        --cur;
      }
      return true;
    case kDelete:
      if (k.mods & ModShift) break;
      if (!clearIfSelected() && cur < len) text.erase(static_cast<std::size_t>(cur), 1);
      return true;
    case kInsert:
      if (k.mods & ModShift) {
        std::u32string clip;
        if (plat::clipboardGet(clip)) paste(clip);
        return true;
      }
      break;
    default:
      break;
  }
  if (ctrl && k.code == 'V') {
    std::u32string clip;
    if (plat::clipboardGet(clip)) paste(clip);
    return true;
  }
  if (ctrl && k.code == 'A') {
    selAll = !text.empty();
    return true;
  }
  if (k.ch) {
    clearIfSelected();
    text.insert(text.begin() + cur, k.ch);
    ++cur;
    return true;
  }
  return false;
}

void InputLine::paste(std::u32string_view s) {
  const std::size_t nl = s.find_first_of(U"\r\n");
  if (nl != std::u32string_view::npos) s = s.substr(0, nl);
  if (selAll) {
    text.clear();
    cur = 0;
    selAll = false;
  }
  text.insert(static_cast<std::size_t>(cur), s);
  cur += static_cast<int>(s.size());
}

void InputLine::click(int relX) {
  selAll = false;
  cur = std::clamp(scroll + relX - 1, 0, static_cast<int>(text.size()));
}

// --- buttons ---

int buttonWidth(std::u32string_view label) { return std::max(10, hotTextWidth(label) + 4); }

int drawButton(ScreenBuffer& sb, int x, int y, std::u32string_view label, bool focused, const Theme& t) {
  const int w = buttonWidth(label);
  const Attr face = focused ? t.buttonFocused : t.button;
  const Attr hot{t.buttonHot.fg, face.bg};
  sb.fill({x, y, w - 1, 1}, U' ', face);
  const int tx = x + (w - 1 - hotTextWidth(label)) / 2;
  sb.hotText(tx, y, label, face, hot);
  if (focused) {
    sb.put(x, y, U'►', face);
    sb.put(x + w - 2, y, U'◄', face);
  }
  sb.put(x + w - 1, y, U'▄', t.buttonShadow);
  for (int i = 1; i < w; ++i) sb.put(x + i, y + 1, U'▀', t.buttonShadow);
  return w - 1;
}

// --- MessageDialog ---

MessageDialog::MessageDialog(const Theme& t, std::u32string title, std::u32string text,
                             std::vector<ButtonSpec> buttons, int cancelResult, int focus)
    : theme_(t),
      title_(std::move(title)),
      text_(std::move(text)),
      buttons_(std::move(buttons)),
      cancel_(cancelResult),
      focus_(focus) {}

void MessageDialog::layout(int screenW, int screenH) {
  int buttonsW = 0;
  for (const auto& b : buttons_) buttonsW += buttonWidth(b.label) + 2;
  const int maxText = std::max(20, std::min(56, screenW - 10));
  lines_ = wrap(text_, maxText);
  int longest = 0;
  for (const auto& l : lines_) longest = std::max(longest, static_cast<int>(l.size()));
  const int w = std::min(screenW - 2, std::max({longest + 6, buttonsW + 4, 34}));
  const int h = std::min(screenH - 1, static_cast<int>(lines_.size()) + 6);
  bounds = {(screenW - w) / 2, std::max(0, (screenH - h) / 2 - 1), w, h};

  buttonRects_.clear();
  int x = bounds.x + (bounds.w - (buttonsW - 2)) / 2;
  const int y = bounds.bottom() - 3;
  for (const auto& b : buttons_) {
    const int bw = buttonWidth(b.label);
    buttonRects_.push_back({x, y, bw - 1, 1});
    x += bw + 2;
  }
}

void MessageDialog::draw(ScreenBuffer& sb) {
  drawDialogBox(sb, bounds, title_, theme_);
  for (std::size_t i = 0; i < lines_.size() && static_cast<int>(i) < bounds.h - 6; ++i) {
    const int lw = static_cast<int>(lines_[i].size());
    const int x = lines_.size() == 1 ? bounds.x + (bounds.w - lw) / 2 : bounds.x + 3;
    sb.text(x, bounds.y + 2 + static_cast<int>(i), lines_[i], theme_.dlgText, bounds.w - 4);
  }
  for (std::size_t i = 0; i < buttons_.size(); ++i) {
    drawButton(sb, buttonRects_[i].x, buttonRects_[i].y, buttons_[i].label, static_cast<int>(i) == focus_, theme_);
  }
}

bool MessageDialog::handleEvent(const Event& e) {
  const int n = static_cast<int>(buttons_.size());
  if (e.type == EventType::Key) {
    const KeyEvent& k = e.key;
    switch (k.code) {
      case kEscape:
        result = cancel_;
        done = true;
        return true;
      case kEnter:
        result = buttons_[static_cast<std::size_t>(focus_)].result;
        done = true;
        return true;
      case kTab:
        focus_ = (k.mods & ModShift) ? (focus_ + n - 1) % n : (focus_ + 1) % n;
        return true;
      case kRight:
      case kDown:
        focus_ = (focus_ + 1) % n;
        return true;
      case kLeft:
      case kUp:
        focus_ = (focus_ + n - 1) % n;
        return true;
      default:
        break;
    }
    if (const char32_t c = pressedLetter(k)) {
      for (const auto& b : buttons_) {
        if (hotKeyOf(b.label) == c) {
          result = b.result;
          done = true;
          return true;
        }
      }
    }
    return true;  // modal: swallow everything else
  }
  if (e.type == EventType::Mouse && e.mouse.kind == MouseKind::Down && e.mouse.button == 1) {
    if (isCloseBox(bounds, e.mouse.x, e.mouse.y)) {
      result = cancel_;
      done = true;
      return true;
    }
    for (std::size_t i = 0; i < buttonRects_.size(); ++i) {
      if (buttonRects_[i].contains(e.mouse.x, e.mouse.y)) {
        result = buttons_[i].result;
        done = true;
        return true;
      }
    }
  }
  return true;
}

// --- InputDialog ---

InputDialog::InputDialog(const Theme& t, std::u32string title, std::u32string label, std::u32string initial)
    : theme_(t), title_(std::move(title)), label_(std::move(label)) {
  input_.set(std::move(initial));
}

void InputDialog::layout(int screenW, int screenH) {
  const int w = std::min(screenW - 2, std::max(60, hotTextWidth(label_) + 8));
  const int h = 8;
  bounds = {(screenW - w) / 2, std::max(0, (screenH - h) / 2 - 1), w, h};
  inputRect_ = {bounds.x + 3, bounds.y + 3, bounds.w - 6, 1};
  const int okW = buttonWidth(U"O~K~");
  const int cancelW = buttonWidth(U"Cancel");
  const int bx = bounds.right() - 3 - okW - 2 - cancelW;
  okRect_ = {bx, bounds.y + 5, okW - 1, 1};
  cancelRect_ = {bx + okW + 2, bounds.y + 5, cancelW - 1, 1};
}

void InputDialog::draw(ScreenBuffer& sb) {
  drawDialogBox(sb, bounds, title_, theme_);
  sb.hotText(bounds.x + 3, bounds.y + 2, label_, theme_.dlgText, theme_.dlgHot);
  input_.draw(sb, inputRect_.x, inputRect_.y, inputRect_.w, theme_, focus_ == 0);
  drawButton(sb, okRect_.x, okRect_.y, U"O~K~", focus_ == 1, theme_);
  drawButton(sb, cancelRect_.x, cancelRect_.y, U"Cancel", focus_ == 2, theme_);
}

bool InputDialog::cursor(int& x, int& y, bool& block) const {
  if (focus_ != 0) return false;
  x = input_.cursorX(inputRect_.x);
  y = inputRect_.y;
  block = false;
  return true;
}

bool InputDialog::handleEvent(const Event& e) {
  if (e.type == EventType::Paste) {
    if (focus_ == 0) input_.paste(e.text);
    return true;
  }
  if (e.type == EventType::Key) {
    const KeyEvent& k = e.key;
    if (k.code == kEscape) {
      result = kCancel;
      done = true;
      return true;
    }
    if (k.code == kEnter) {
      result = focus_ == 2 ? kCancel : kOk;
      done = true;
      return true;
    }
    if (k.code == kTab) {
      focus_ = (k.mods & ModShift) ? (focus_ + 2) % 3 : (focus_ + 1) % 3;
      return true;
    }
    if (focus_ == 0) {
      input_.key(k);
    } else if (k.code == kLeft || k.code == kRight) {
      focus_ = focus_ == 1 ? 2 : 1;
    }
    return true;
  }
  if (e.type == EventType::Mouse && e.mouse.kind == MouseKind::Down && e.mouse.button == 1) {
    const int x = e.mouse.x, y = e.mouse.y;
    if (isCloseBox(bounds, x, y) || cancelRect_.contains(x, y)) {
      result = kCancel;
      done = true;
    } else if (okRect_.contains(x, y)) {
      result = kOk;
      done = true;
    } else if (inputRect_.contains(x, y)) {
      focus_ = 0;
      input_.click(x - inputRect_.x);
    }
  }
  return true;
}

// --- TextViewer ---

TextViewer::TextViewer(const Theme& t, std::u32string title, std::vector<std::u32string> lines)
    : theme_(t), title_(std::move(title)), lines_(std::move(lines)) {}

void TextViewer::layout(int screenW, int screenH) {
  int longest = 0;
  for (const auto& l : lines_) longest = std::max(longest, hotTextWidth(l));
  const int w = std::min(screenW - 4, std::max(50, longest + 4));
  const int h = std::min(screenH - 4, static_cast<int>(lines_.size()) + 2);
  bounds = {(screenW - w) / 2, std::max(1, (screenH - h) / 2), w, h};
  scrollBy(0);
}

void TextViewer::scrollBy(int n) {
  const int page = std::max(1, bounds.h - 2);
  const int maxTop = std::max(0, static_cast<int>(lines_.size()) - page);
  top_ = std::clamp(top_ + n, 0, maxTop);
}

void TextViewer::draw(ScreenBuffer& sb) {
  sb.fill(bounds, U' ', theme_.helpText);
  sb.frame(bounds, theme_.helpFrame, true);
  drawFrameTitle(sb, bounds, title_, theme_.helpFrame);
  sb.put(bounds.x + 2, bounds.y, U'[', theme_.helpFrame);
  sb.put(bounds.x + 3, bounds.y, U'■', theme_.helpKey);
  sb.put(bounds.x + 4, bounds.y, U']', theme_.helpFrame);
  sb.shadow(bounds, theme_.shadow);
  const int page = bounds.h - 2;
  for (int i = 0; i < page && top_ + i < static_cast<int>(lines_.size()); ++i) {
    sb.hotText(bounds.x + 2, bounds.y + 1 + i, lines_[static_cast<std::size_t>(top_ + i)], theme_.helpText,
               theme_.helpKey, bounds.w - 3);
  }
  const int maxTop = std::max(0, static_cast<int>(lines_.size()) - page);
  if (maxTop > 0) drawVScrollBar(sb, bounds.right() - 1, bounds.y + 1, page, top_, maxTop, theme_);
}

bool TextViewer::handleEvent(const Event& e) {
  const int page = std::max(1, bounds.h - 3);
  if (e.type == EventType::Key) {
    switch (e.key.code) {
      case kEscape:
      case kEnter:
      case kF1:
        done = true;
        break;
      case kUp: scrollBy(-1); break;
      case kDown: scrollBy(1); break;
      case kPgUp: scrollBy(-page); break;
      case kPgDn: scrollBy(page); break;
      case kHome: scrollBy(-1000000); break;
      case kEnd: scrollBy(1000000); break;
      default: break;
    }
    return true;
  }
  if (e.type == EventType::Mouse) {
    const MouseEvent& m = e.mouse;
    if (m.kind == MouseKind::Wheel) {
      scrollBy(m.wheel * 3);
    } else if (m.kind == MouseKind::Down && m.button == 1) {
      if (isCloseBox(bounds, m.x, m.y) || !bounds.contains(m.x, m.y)) {
        done = true;
      } else if (m.x == bounds.right() - 1) {
        if (m.y == bounds.y + 1) scrollBy(-1);
        else if (m.y == bounds.bottom() - 2) scrollBy(1);
        else if (m.y < bounds.y + bounds.h / 2) scrollBy(-page);
        else scrollBy(page);
      }
    }
  }
  return true;
}

}  // namespace tv
