#pragma once
// A document: the text, where it lives on disk, how it's encoded, and its
// undo history. Several views may share one document (from M3).

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include "editor/text_buffer.h"

struct Language;  // editor/syntax.h

// What kind of edit a step is. Consecutive Typing, Backspace or Delete edits
// at the same spot merge into one undo step.
enum class EditKind { Other, Typing, Backspace, Delete, Paste };

struct SelState {
  Pos cursor;
  Pos anchor;
};

class Document {
 public:
  TextBuffer buf;
  std::filesystem::path path;  // empty = never saved
  Encoding encoding = Encoding::Utf8;
  Eol eol = Eol::CRLF;

  bool load(const std::filesystem::path& p, std::u32string& error, bool& mixedEol);
  // On success `fellBack` says whether a Windows-1252 file had to become UTF-8.
  bool save(const std::filesystem::path& p, std::u32string& error, bool& fellBack);

  std::u32string displayName() const;  // file name, or NONAME00.TXT, NONAME01.TXT...
  int untitledNumber = 0;
  bool untitled() const { return path.empty(); }

  // --- editing, recorded for undo ---
  // Every change happens between beginStep and endStep. A step with no changes
  // leaves no trace. `tryMerge` asks to extend the previous step of the same kind.
  void beginStep(EditKind kind, SelState before, bool tryMerge);
  Pos insert(Pos at, std::u32string_view text);
  std::u32string erase(Pos a, Pos b);
  void endStep(SelState after);

  bool canUndo() const { return !undo_.empty(); }
  bool canRedo() const { return !redo_.empty(); }
  bool undo(SelState& sel);  // sel receives the selection to restore
  bool redo(SelState& sel);

  bool modified() const { return currentId() != savedId_; }
  void markSaved();
  void breakMerge() { mergeBroken_ = true; }
  void resetHistory();

  // Increments on every change to the text, including undo and redo.
  std::uint64_t changeCount() const { return changes_; }

  // Syntax colouring cache, filled in by the views as they draw: the lexer
  // state at the start of each line. Entries [0, synValid] are up to date;
  // every change marks the lines after it stale.
  const Language* synLang = nullptr;
  std::vector<std::uint8_t> synState{0};
  int synValid = 0;
  void synTouch(int line) {
    if (line < synValid) synValid = line < 0 ? 0 : line;
  }

 private:
  struct Op {
    bool insert;
    Pos at;
    std::u32string text;
  };
  struct Step {
    std::uint64_t id;
    EditKind kind;
    std::vector<Op> ops;
    SelState before;
    SelState after;
  };

  void ensureStep();
  std::uint64_t currentId() const { return undo_.empty() ? 0 : undo_.back().id; }

  std::vector<Step> undo_;
  std::vector<Step> redo_;
  std::uint64_t nextId_ = 1;
  std::uint64_t savedId_ = 0;
  std::uint64_t changes_ = 0;
  bool mergeBroken_ = true;

  // State of the step in progress.
  bool inStep_ = false;
  bool stepStarted_ = false;  // has the step been pushed (or merged into) yet?
  bool stepMerge_ = false;
  EditKind stepKind_ = EditKind::Other;
  SelState stepBefore_{};
};
