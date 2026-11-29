#pragma once
// A window onto a document: cursor, selection, Borland block, scrolling,
// mouse, and the Turbo Vision-style frame with its scroll bars.

#include <functional>
#include <string>
#include <utility>
#include <vector>

#include "editor/commands.h"
#include "editor/document.h"
#include "tv/theme.h"
#include "tv/view.h"

class EditorView : public tv::View {
 public:
  EditorView(Document* doc, const tv::Theme* theme);

  void setDocument(Document* doc);
  Document& document() { return *doc_; }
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
  bool overwrite() const { return overwrite_; }
  bool hasSelection() const { return cur_ != anchor_; }
  bool canCopy() const {
    Pos a, b;
    return activeRange(a, b);
  }

  // --- for Find and Replace ---
  bool selectionRange(Pos& a, Pos& b) const { return activeRange(a, b); }  // selection, else the block
  std::u32string singleLineSelection() const;  // the selected text if it's on one line
  void select(Pos a, Pos b);                    // anchor at a, cursor at b, centred if off screen
  Pos replaceRange(Pos a, Pos b, std::u32string_view text);  // one undo step; returns the new text's end
  // Several replacements as one undo step. Ranges must not overlap.
  void replaceRanges(const std::vector<std::pair<Pos, Pos>>& ranges, const std::vector<std::u32string>& texts);

  // Status-line messages (text, isError).
  std::function<void(const std::u32string&, bool)> onMessage;

  int tabSize = 4;
  bool useTabs = false;
  bool autoIndent = true;
  bool syntax = true;  // colour the text by its language
  int windowNumber = 1;
  bool active = true;
  bool zoomed = false;    // shows the restore icon instead of the zoom icon
  bool dragging = false;  // being moved or resized: drawn with a thin green frame

 private:
  tv::Rect textRect() const;
  int visualCol(int line, int col) const;
  int colFromVisual(int line, int vx) const;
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

  // Edits. All changes go through these so the block marks follow the text.
  void beginEdit(EditKind kind, bool tryMerge);
  void endEdit(EditKind kind);
  Pos ins(Pos at, std::u32string_view text);
  void del(Pos a, Pos b);
  void deleteSelection();
  void indentLines(int l1, int l2, bool indent);
  void moveLines(int dir);
  void clampMarks();

  bool bracketPair(Pos& a, Pos& b) const;  // the bracket at/before the cursor and its match
  bool findMatch(Pos at, Pos& match) const;

  void vScrollClick(int y);
  void hScrollClick(int x);

  Document* doc_;
  const tv::Theme* theme_;

  Pos cur_{}, anchor_{};
  Pos blockB_{}, blockE_{};
  bool blockBSet_ = false, blockESet_ = false, blockShown_ = false;
  int prefVx_ = -1;  // remembered column for up/down movement
  int top_ = 0, left_ = 0;
  bool overwrite_ = false;

  EditKind lastEditKind_ = EditKind::Other;
  Pos lastEditPos_{-1, -1};
  char32_t lastTyped_ = 0;

  Pos marks_[10]{};
  bool markSet_[10]{};

  bool dragging_ = false;
  int dragMode_ = 1;  // 1 chars, 2 words, 3 lines
  Pos dragA_{}, dragB_{};
};
