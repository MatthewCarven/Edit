#pragma once
// A window onto a document: cursor, selection (stream or column), Borland
// block, scrolling, mouse, and the Turbo Vision-style frame with its scroll
// bars. Several views can share one document; each follows the others' edits.

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "editor/columns.h"
#include "editor/commands.h"
#include "editor/document.h"
#include "tv/theme.h"
#include "tv/view.h"

class EditorView : public tv::View, private DocObserver {
 public:
  EditorView(Document* doc, const tv::Theme* theme);
  ~EditorView() override;
  EditorView(const EditorView&) = delete;
  EditorView& operator=(const EditorView&) = delete;

  void setDocument(Document* doc);  // starts afresh at the top
  Document& document() { return *doc_; }
  const Document& document() const { return *doc_; }
  void setTheme(const tv::Theme* t) { theme_ = t; }

  void draw(tv::ScreenBuffer& sb) override;
  bool handleEvent(const tv::Event& e) override;  // mouse
  bool cursor(int& x, int& y, bool& block) const override;

  // Runs an editing or movement command. `extend` = Shift was held.
  bool exec(Cmd c, bool extend);
  void typeChar(char32_t ch);
  void pasteText(std::u32string text);
  void gotoLine(int oneBased);
  void scrollToCursor();

  Pos cursorPos() const { return cur_; }
  Pos anchorPos() const { return anchor_; }
  int topLine() const { return top_; }
  bool overwrite() const { return overwrite_; }
  bool hasSelection() const;
  bool columnMode() const { return colSel_; }
  bool canCopy() const {
    Pos a, b;
    return activeRange(a, b);
  }

  // Puts the cursor and scroll position back (a restored session, a new view).
  void restoreState(Pos cursor, int top);
  // Replaces the whole text as one undo step (a recovered file).
  void replaceAll(std::u32string_view text);

  // --- for Find and Replace ---
  bool selectionRange(Pos& a, Pos& b) const { return activeRange(a, b); }  // selection, else the block
  std::u32string singleLineSelection() const;  // the selected text if it's on one line
  void select(Pos a, Pos b);                    // anchor at a, cursor at b, centred if off screen
  Pos replaceRange(Pos a, Pos b, std::u32string_view text);  // one undo step; returns the new text's end
  // Several replacements as one undo step. Ranges must not overlap.
  void replaceRanges(const std::vector<std::pair<Pos, Pos>>& ranges, const std::vector<std::u32string>& texts);

  // --- drag auto-scroll ---
  // True while a selection drag is held with the mouse outside the text:
  // the app then calls dragTick() every few tens of milliseconds, which
  // scrolls on towards the mouse as if it had moved.
  bool dragOutside() const;
  void dragTick();

  // Status-line messages (text, isError).
  std::function<void(const std::u32string&, bool)> onMessage;

  int tabSize = 4;
  bool useTabs = false;
  bool autoIndent = true;
  bool syntax = true;  // colour the text by its language
  bool readOnly = false;  // the clipboard window: movement and copying only
  int windowNumber = 1;
  int viewNumber = 0;     // 1, 2... when several windows show the same file (":2" in the title)
  bool active = true;
  bool zoomed = false;    // shows the restore icon instead of the zoom icon
  bool dragging = false;  // being moved or resized: drawn with a thin green frame

 private:
  tv::Rect textRect() const;
  int visualCol(int line, int col) const;
  int colFromVisual(int line, int vx) const;
  int cursorVx() const;  // the cursor's cell: in column mode it can be past the line's end
  Pos posFromPoint(int x, int y) const;
  int maxTop() const;
  void scrollBy(int lines);
  void moveTo(Pos p, bool extend, bool keepPrefX = false);
  void moveVert(int lines, bool extend);
  bool activeRange(Pos& a, Pos& b) const;  // selection, else visible block
  bool blockVisible() const { return blockShown_ && blockB_ < blockE_; }
  void selectedLines(int& l1, int& l2) const;
  Pos wordLeft(Pos p) const;
  Pos wordRight(Pos p) const;
  void wordAt(Pos p, Pos& a, Pos& b) const;
  int firstNonBlank(int line) const;
  void message(const std::u32string& m, bool error = false);
  bool refuseEdit();  // read-only: says so and returns true

  // Column blocks.
  ColumnRect columnRect() const;
  void startColumn();              // from the current selection (or the cursor)
  void columnMove(int dLine, int dCell);
  void syncColumnCursor();         // cur_ and anchor_ from the column's cells
  void copyColumn(bool cut);
  void deleteColumn();             // inside an edit step
  void pasteColumn(const std::vector<std::u32string>& lines);

  // Edits. All changes go through these so the block marks follow the text.
  void beginEdit(EditKind kind, bool tryMerge);
  void endEdit(EditKind kind);
  Pos ins(Pos at, std::u32string_view text);
  void del(Pos a, Pos b);
  void deleteSelection();
  void indentLines(int l1, int l2, bool indent);
  void moveLines(int dir);
  void clampMarks();

  // Another view (or undo/redo) changed the shared text.
  void textInserted(Pos at, Pos end) override;
  void textErased(Pos a, Pos b) override;

  bool bracketPair(Pos& a, Pos& b) const;  // the bracket at/before the cursor and its match
  bool findMatch(Pos at, Pos& match) const;

  void vScrollClick(int y);
  void hScrollClick(int x);
  void dragTo(int x, int y);

  Document* doc_;
  const tv::Theme* theme_;

  Pos cur_{}, anchor_{};
  Pos blockB_{}, blockE_{};
  bool blockBSet_ = false, blockESet_ = false, blockShown_ = false;
  int prefVx_ = -1;  // remembered column for up/down movement
  int top_ = 0, left_ = 0;
  bool overwrite_ = false;

  // Column selection: from (colAnchorLine_, colAnchorVx_) to (cur_.line,
  // colCurVx_), in cells, so it can reach past the ends of short lines.
  bool colSel_ = false;
  int colAnchorLine_ = 0, colAnchorVx_ = 0, colCurVx_ = 0;

  EditKind lastEditKind_ = EditKind::Other;
  Pos lastEditPos_{-1, -1};
  char32_t lastTyped_ = 0;

  Pos marks_[10]{};
  bool markSet_[10]{};

  bool dragging_ = false;
  int dragMode_ = 1;  // 1 chars, 2 words, 3 lines, 4 column
  Pos dragA_{}, dragB_{};
  int dragX_ = 0, dragY_ = 0;  // where the mouse was last seen during a drag
};
