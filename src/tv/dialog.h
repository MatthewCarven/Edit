#pragma once
// Dialogs built from controls, as in Turbo Vision: labels, input lines,
// buttons, check boxes, radio buttons and list boxes in a grey box. Tab moves
// between controls, Alt+letter jumps to one, Enter presses the default
// button, Esc cancels.

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "tv/dialogs.h"
#include "tv/theme.h"
#include "tv/view.h"

namespace tv {

class Dialog;

class Control {
 public:
  virtual ~Control() = default;

  Rect r;               // relative to the dialog's top-left corner
  std::u32string hint;  // status line while this control has the focus
  Dialog* owner = nullptr;

  virtual bool focusable() const { return true; }
  virtual void draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) = 0;
  virtual bool key(const KeyEvent& k) {
    (void)k;
    return false;
  }
  virtual bool paste(std::u32string_view s) {
    (void)s;
    return false;
  }
  // Mouse events, with rx/ry relative to the control.
  virtual bool mouse(const MouseEvent& m, int rx, int ry) {
    (void)m;
    (void)rx;
    (void)ry;
    return false;
  }
  virtual bool cursor(Rect abs, int& x, int& y) const {
    (void)abs;
    (void)x;
    (void)y;
    return false;
  }
  // Alt+letter (or the plain letter when the focus is on something that
  // doesn't type). Returns true if the letter belongs to this control.
  virtual bool hotkey(char32_t c) {
    (void)c;
    return false;
  }
  // Plain letters go to this control rather than to hot keys.
  virtual bool takesText() const { return false; }
};

class Label : public Control {
 public:
  Label(Rect r, std::u32string text, Control* link);
  bool focusable() const override { return false; }
  void draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) override;
  bool hotkey(char32_t c) override;

  std::u32string text;
  Control* link;
};

class StaticText : public Control {
 public:
  StaticText(Rect r, std::u32string text);
  bool focusable() const override { return false; }
  void draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) override;

  std::u32string text;  // '\n' starts a new row
};

class InputField : public Control {
 public:
  InputField(Rect r, std::u32string text);
  void draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) override;
  bool key(const KeyEvent& k) override;
  bool paste(std::u32string_view s) override;
  bool mouse(const MouseEvent& m, int rx, int ry) override;
  bool cursor(Rect abs, int& x, int& y) const override;
  bool takesText() const override { return true; }

  const std::u32string& text() const { return line.text; }
  void set(std::u32string t) { line.set(std::move(t)); }

  InputLine line;
};

class Button : public Control {
 public:
  // The rectangle's width is worked out from the label.
  Button(int x, int y, std::u32string label, int result, bool isDefault = false);
  void draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) override;
  bool key(const KeyEvent& k) override;
  bool mouse(const MouseEvent& m, int rx, int ry) override;
  bool hotkey(char32_t c) override;
  void press();

  std::u32string label;
  int result;
  bool isDefault;
  std::function<void()> onPress;  // instead of closing the dialog with `result`
};

// A column of [X] boxes.
class CheckBoxes : public Control {
 public:
  CheckBoxes(Rect r, std::vector<std::u32string> items);
  void draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) override;
  bool key(const KeyEvent& k) override;
  bool mouse(const MouseEvent& m, int rx, int ry) override;
  bool hotkey(char32_t c) override;

  std::vector<std::u32string> items;
  std::vector<bool> values;
  int cur = 0;
};

// A column of (•) choices, one of which is on.
class RadioButtons : public Control {
 public:
  RadioButtons(Rect r, std::vector<std::u32string> items, int value);
  void draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) override;
  bool key(const KeyEvent& k) override;
  bool mouse(const MouseEvent& m, int rx, int ry) override;
  bool hotkey(char32_t c) override;

  std::vector<std::u32string> items;
  int value;
  int cur;
};

// A scrolling list with a cursor. Letters jump to the next item that starts
// with them.
class ListBox : public Control {
 public:
  explicit ListBox(Rect r);
  void draw(ScreenBuffer& sb, Rect abs, const Theme& t, bool focused) override;
  bool key(const KeyEvent& k) override;
  bool mouse(const MouseEvent& m, int rx, int ry) override;

  void setItems(std::vector<std::u32string> items, std::vector<bool> special = {});
  void setCur(int i);  // moves the cursor and scrolls it into view (no onChange)
  int count() const { return static_cast<int>(items_.size()); }
  int cur() const { return cur_; }

  std::function<void()> onChange;    // the cursor moved
  std::function<void()> onActivate;  // Enter or a double click

 private:
  void moveTo(int i);
  bool hasScrollBar() const { return count() > r.h; }

  std::vector<std::u32string> items_;
  std::vector<bool> special_;  // drawn in the list's "folder" colour
  int cur_ = 0;
  int top_ = 0;
};

class Dialog : public ModalView {
 public:
  Dialog(const Theme& t, std::u32string title, int w, int h);

  template <class T, class... Args>
  T* add(Args&&... args) {
    auto p = std::make_unique<T>(std::forward<Args>(args)...);
    T* raw = p.get();
    raw->owner = this;
    controls_.push_back(std::move(p));
    if (focus_ < 0 && raw->focusable()) focus_ = static_cast<int>(controls_.size()) - 1;
    return raw;
  }

  void focus(Control* c);
  Control* focused() const;
  // Buttons end the dialog through here; a dialog can override it to check
  // its fields first and stay open.
  virtual void close(int result);

  void layout(int screenW, int screenH) override;
  void draw(ScreenBuffer& sb) override;
  bool handleEvent(const Event& e) override;
  bool cursor(int& x, int& y, bool& block) const override;
  std::u32string statusHint() const override;

  const Theme& theme;

 protected:
  Rect absRect(const Control& c) const { return {bounds.x + c.r.x, bounds.y + c.r.y, c.r.w, c.r.h}; }
  void cycleFocus(int dir);
  Control* controlAt(int x, int y) const;

  std::u32string title_;
  int w_, h_;
  std::vector<std::unique_ptr<Control>> controls_;
  int focus_ = -1;
  Control* capture_ = nullptr;  // gets the mouse while its button is held
};

}  // namespace tv
