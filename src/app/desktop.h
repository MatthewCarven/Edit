#pragma once
// The desktop: the edit windows between the menu bar and the status line,
// in front-to-back order, with Turbo Vision's window handling: numbers 1-9,
// F6 cycling, zoom, tile, cascade, and moving and resizing by mouse.

#include <memory>
#include <vector>

#include "editor/document.h"
#include "editor/editor_view.h"
#include "tv/screen.h"
#include "tv/theme.h"

struct EditWindow {
  std::unique_ptr<Document> doc;
  std::unique_ptr<EditorView> view;
  tv::Rect restore{};  // where the window was before it was zoomed
};

class Desktop {
 public:
  tv::Rect area;
  std::vector<std::unique_ptr<EditWindow>> wins;  // back to front: the last is the active window

  EditWindow* active() const { return wins.empty() ? nullptr : wins.back().get(); }
  bool empty() const { return wins.empty(); }

  // A new window: the first fills the desktop, later ones step in from the
  // top left. Gets the lowest free number and comes to the front.
  EditWindow* add(std::unique_ptr<Document> doc, const tv::Theme* theme);
  void remove(EditWindow* w);
  void activate(EditWindow* w);
  void next();  // F6: the front window goes to the back
  void prev();  // Shift+F6: the back window comes to the front
  EditWindow* byNumber(int n) const;

  void zoom(EditWindow* w);
  void tile();
  void cascade();
  void setBounds(EditWindow* w, tv::Rect r);  // keeps a minimum size; ends a zoom
  void setArea(tv::Rect r);                   // the terminal was resized

  void draw(tv::ScreenBuffer& sb, const tv::Theme& t);

  // Clicks on a frame (move, resize, zoom, close box), and everything else
  // to the window under the pointer.
  struct MouseResult {
    bool used = false;
    EditWindow* close = nullptr;  // its close box was clicked
  };
  MouseResult mouse(const tv::MouseEvent& m);
  bool dragging() const { return drag_ != Drag::None; }

 private:
  void updateFlags();

  enum class Drag { None, Move, Resize };
  Drag drag_ = Drag::None;
  int dragDx_ = 0, dragDy_ = 0;
  bool editorCapture_ = false;  // a text selection drag is in progress
};
