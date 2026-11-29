#pragma once
// The base of everything on screen, after Turbo Vision's TView.

#include <string>

#include "tv/event.h"
#include "tv/screen.h"

namespace tv {

class View {
 public:
  virtual ~View() = default;

  Rect bounds;

  virtual void draw(ScreenBuffer& sb) = 0;
  // Returns true if the event was used.
  virtual bool handleEvent(const Event& e) {
    (void)e;
    return false;
  }
  // Where the text cursor should be, if this view shows one.
  virtual bool cursor(int& x, int& y, bool& block) const {
    (void)x;
    (void)y;
    (void)block;
    return false;
  }
};

// A view that runs its own event loop until it sets `done` (dialogs).
class ModalView : public View {
 public:
  bool done = false;
  int result = 0;
  // Called before every frame with the screen size.
  virtual void layout(int screenW, int screenH) = 0;
  // Key hints for the status line while this view is up ("~Esc~ Cancel").
  virtual std::u32string statusHint() const { return {}; }
};

}  // namespace tv
