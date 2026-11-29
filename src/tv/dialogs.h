#pragma once
// Ready-made modal dialogs in the Turbo Vision style: grey box, double
// frame, green buttons with shadows. Message boxes, a one-line input box and
// a text viewer. Dialogs built from controls are in tv/dialog.h.

#include <string>
#include <vector>

#include "tv/theme.h"
#include "tv/view.h"

namespace tv {

enum DialogResult { kCancel = 0, kOk = 1, kYes = 2, kNo = 3, kAll = 4 };

// A one-line text field.
class InputLine {
 public:
  std::u32string text;
  int cur = 0;
  int scroll = 0;
  bool selAll = false;  // the whole text is selected; typing replaces it

  void set(std::u32string t);
  void draw(ScreenBuffer& sb, int x, int y, int w, const Theme& t, bool focused);
  bool key(const KeyEvent& k);
  void paste(std::u32string_view s);
  void click(int relX);
  int cursorX(int x) const { return x + 1 + cur - scroll; }
};

struct ButtonSpec {
  std::u32string label;  // "~Y~es": the letter between tildes is the hotkey
  int result;
};

// Draws one button; returns its clickable width.
int drawButton(ScreenBuffer& sb, int x, int y, std::u32string_view label, bool focused, const Theme& t);
int buttonWidth(std::u32string_view label);

class MessageDialog : public ModalView {
 public:
  MessageDialog(const Theme& t, std::u32string title, std::u32string text, std::vector<ButtonSpec> buttons,
                int cancelResult, int focus = 0);
  void layout(int screenW, int screenH) override;
  std::u32string statusHint() const override { return U" ~Tab~ Next button  ~Enter~ Choose  ~Esc~ Cancel"; }

  int avoidRow = -1;  // a screen row to keep clear (the text a Replace prompt is asking about)
  void draw(ScreenBuffer& sb) override;
  bool handleEvent(const Event& e) override;

 private:
  const Theme& theme_;
  std::u32string title_;
  std::u32string text_;
  std::vector<std::u32string> lines_;
  std::vector<ButtonSpec> buttons_;
  std::vector<Rect> buttonRects_;
  int cancel_;
  int focus_;
};

class InputDialog : public ModalView {
 public:
  InputDialog(const Theme& t, std::u32string title, std::u32string label, std::u32string initial);
  void layout(int screenW, int screenH) override;
  void draw(ScreenBuffer& sb) override;
  bool handleEvent(const Event& e) override;
  bool cursor(int& x, int& y, bool& block) const override;
  std::u32string statusHint() const override { return U" ~Enter~ OK  ~Esc~ Cancel  ~Tab~ Next"; }
  const std::u32string& value() const { return input_.text; }

 private:
  const Theme& theme_;
  std::u32string title_;
  std::u32string label_;
  InputLine input_;
  int focus_ = 0;  // 0 input, 1 OK, 2 Cancel
  Rect inputRect_;
  Rect okRect_, cancelRect_;
};

// A scrollable page of text with ~highlighted~ runs (the help screen).
class TextViewer : public ModalView {
 public:
  TextViewer(const Theme& t, std::u32string title, std::vector<std::u32string> lines);
  void layout(int screenW, int screenH) override;
  std::u32string statusHint() const override { return U" ~↑↓~ ~PgUp~ ~PgDn~ Scroll  ~Esc~ Close"; }
  void draw(ScreenBuffer& sb) override;
  bool handleEvent(const Event& e) override;

 private:
  void scrollBy(int n);
  const Theme& theme_;
  std::u32string title_;
  std::vector<std::u32string> lines_;
  int top_ = 0;
};

// Shared by dialogs and windows.
void drawDialogBox(ScreenBuffer& sb, const Rect& r, std::u32string_view title, const Theme& t);
bool isCloseBox(const Rect& r, int x, int y);  // the [■] in a frame's top-left
void drawFrameTitle(ScreenBuffer& sb, const Rect& r, std::u32string_view title, Attr a);
void drawVScrollBar(ScreenBuffer& sb, int x, int y, int h, int pos, int max, const Theme& t);
void drawHScrollBar(ScreenBuffer& sb, int x, int y, int w, int pos, int max, const Theme& t);

}  // namespace tv
