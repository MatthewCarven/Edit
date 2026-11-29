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

// A window: a view onto a document that other windows may share (Window >
// New view). The view is declared after the document so it is destroyed
// first, while it can still let go of the document.
struct EditWindow {
  std::shared_ptr<Document> doc;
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
  EditWindow* add(std::shared_ptr<Document> doc, const tv::Theme* theme);
  int viewsOf(const Document* d) const;  // how many windows show it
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

  // A text selection is being dragged with the mouse held outside the text:
  // the app calls dragTick() often, to keep scrolling.
  bool autoScrolling() const;
  void dragTick();

 private:
  void updateFlags();

  enum class Drag { None, Move, Resize };
  Drag drag_ = Drag::None;
  int dragDx_ = 0, dragDy_ = 0;
  bool editorCapture_ = false;  // a text selection drag is in progress
};
