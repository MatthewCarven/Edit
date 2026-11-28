// Unit tests for the parts of Edit that don't need a console: the text buffer,
// file encodings and line endings, and undo/redo. No framework: each CHECK
// prints the failing expression and the run exits non-zero if any failed.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "editor/document.h"
#include "editor/text_buffer.h"
#include "util/utf.h"

namespace fs = std::filesystem;

static int g_checks = 0;
static int g_failures = 0;

#define CHECK(expr)                                                     \
  do {                                                                  \
    ++g_checks;                                                         \
    if (!(expr)) {                                                      \
      ++g_failures;                                                     \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr);       \
    }                                                                   \
  } while (0)

static std::u32string U(const char* s) { return utf::u32(s); }

static void testInsertErase() {
  TextBuffer b;
  CHECK(b.lineCount() == 1);
  Pos e = b.insert({0, 0}, U"hello");
  CHECK(e == (Pos{0, 5}));
  e = b.insert({0, 5}, U"\nworld\n!");
  CHECK(e == (Pos{2, 1}));
  CHECK(b.lineCount() == 3);
  CHECK(b.line(1) == U"world");
  CHECK(b.allText() == U"hello\nworld\n!");

  // Insert in the middle of a line, with a break.
  e = b.insert({1, 2}, U"XX\nYY");
  CHECK(e == (Pos{2, 2}));
  CHECK(b.allText() == U"hello\nwoXX\nYYrld\n!");

  CHECK(b.text({0, 3}, {2, 2}) == U"lo\nwoXX\nYY");
  b.erase({0, 3}, {2, 2});
  CHECK(b.allText() == U"helrld\n!");
  b.erase({0, 6}, {1, 0});  // join lines
  CHECK(b.allText() == U"helrld!");
  b.erase({0, 2}, {0, 1});  // reversed order is fine
  CHECK(b.allText() == U"hlrld!");

  CHECK(TextBuffer::endOf({3, 4}, U"ab") == (Pos{3, 6}));
  CHECK(TextBuffer::endOf({3, 4}, U"ab\ncde") == (Pos{4, 3}));
  CHECK(TextBuffer::endOf({3, 4}, U"\n") == (Pos{4, 0}));

  CHECK(b.clamp({-5, 3}) == (Pos{0, 0}));
  CHECK(b.clamp({9, 9}) == (Pos{0, 6}));
  CHECK(b.clamp({0, 99}) == (Pos{0, 6}));
}

static void testDecodeEncode() {
  // Plain UTF-8, CRLF.
  {
    std::string bytes = "caf\xC3\xA9\r\nline2\r\n";
    DecodedText d = decodeText(bytes);
    CHECK(d.encoding == Encoding::Utf8);
    CHECK(d.eol == Eol::CRLF);
    CHECK(!d.mixedEol);
    CHECK(d.text == U("café\nline2\n"));
    CHECK(encodeText(d.text, d.encoding, d.eol).bytes == bytes);
  }
  // UTF-8 with BOM, LF.
  {
    std::string bytes = "\xEF\xBB\xBFone\ntwo";
    DecodedText d = decodeText(bytes);
    CHECK(d.encoding == Encoding::Utf8Bom);
    CHECK(d.eol == Eol::LF);
    CHECK(d.text == U"one\ntwo");
    CHECK(encodeText(d.text, d.encoding, d.eol).bytes == bytes);
  }
  // Old Mac CR.
  {
    DecodedText d = decodeText("a\rb\r");
    CHECK(d.eol == Eol::CR);
    CHECK(d.text == U"a\nb\n");
  }
  // Mixed endings: the majority wins and it's flagged.
  {
    DecodedText d = decodeText("a\nb\nc\r\nd");
    CHECK(d.mixedEol);
    CHECK(d.eol == Eol::LF);
    CHECK(d.text == U"a\nb\nc\nd");
  }
  // No line breaks: Windows default, not mixed.
  {
    DecodedText d = decodeText("x");
    CHECK(d.eol == Eol::CRLF);
    CHECK(!d.mixedEol);
    DecodedText empty = decodeText("");
    CHECK(empty.text.empty());
    CHECK(empty.encoding == Encoding::Utf8);
  }
  // Not valid UTF-8: read as Windows-1252, written back byte for byte.
  {
    std::string bytes = "caf\xE9 \x80 \x93quoted\x94\r\n";
    DecodedText d = decodeText(bytes);
    CHECK(d.encoding == Encoding::Ansi);
    CHECK(d.text == U("café € “quoted”\n"));
    EncodedText e = encodeText(d.text, d.encoding, d.eol);
    CHECK(!e.fellBack);
    CHECK(e.bytes == bytes);
  }
  // Every one of the 256 bytes survives a Windows-1252 round trip.
  {
    std::string all;
    for (int i = 0; i < 256; ++i) {
      if (i != '\r' && i != '\n') all.push_back(static_cast<char>(i));
    }
    DecodedText d = decodeText(all);
    CHECK(d.encoding == Encoding::Ansi);
    CHECK(encodeText(d.text, d.encoding, d.eol).bytes == all);
  }
  // A 1252 file that gains a character 1252 can't hold falls back to UTF-8.
  {
    EncodedText e = encodeText(U("snow ☃"), Encoding::Ansi, Eol::CRLF);
    CHECK(e.fellBack);
    CHECK(e.encoding == Encoding::Utf8);
    CHECK(e.bytes == "snow \xE2\x98\x83");
  }
  // UTF-16 LE and BE with BOMs, including a character outside the BMP.
  {
    std::u32string text = U("A😀\nB");
    for (Encoding enc : {Encoding::Utf16LE, Encoding::Utf16BE}) {
      EncodedText e = encodeText(text, enc, Eol::CRLF);
      DecodedText d = decodeText(e.bytes);
      CHECK(d.encoding == enc);
      CHECK(d.eol == Eol::CRLF);
      CHECK(d.text == text);
    }
    EncodedText le = encodeText(U"A", Encoding::Utf16LE, Eol::CRLF);
    CHECK(le.bytes == std::string("\xFF\xFE" "A\0", 4));
  }
  // Overlong and surrogate forms are not UTF-8.
  {
    std::u32string out;
    CHECK(!utf::decodeUtf8Strict("\xC0\xAF", out));
    CHECK(!utf::decodeUtf8Strict("\xED\xA0\x80", out));
    CHECK(utf::decodeUtf8Strict("\xF0\x9F\x98\x80", out));
    CHECK(out == std::u32string(1, 0x1F600));
  }
}

static void testUndoMerging() {
  Document d;
  SelState s{};

  // Three typed characters merge into one step.
  for (int i = 0; i < 3; ++i) {
    d.beginStep(EditKind::Typing, s, true);
    d.insert({0, i}, std::u32string(1, U'a' + i));
    s.cursor = s.anchor = {0, i + 1};
    d.endStep(s);
  }
  CHECK(d.buf.allText() == U"abc");
  CHECK(d.modified());

  // A paste is always its own step.
  d.beginStep(EditKind::Paste, s, true);
  d.insert({0, 3}, U"\nXY");
  s.cursor = s.anchor = {1, 2};
  d.endStep(s);
  CHECK(d.buf.allText() == U"abc\nXY");

  SelState back{};
  CHECK(d.undo(back));
  CHECK(d.buf.allText() == U"abc");
  CHECK(back.cursor == (Pos{0, 3}));
  CHECK(d.undo(back));
  CHECK(d.buf.allText() == U"");
  CHECK(!d.modified());
  CHECK(!d.undo(back));

  CHECK(d.redo(back));
  CHECK(d.buf.allText() == U"abc");
  CHECK(back.cursor == (Pos{0, 3}));
  CHECK(d.redo(back));
  CHECK(d.buf.allText() == U"abc\nXY");
  CHECK(!d.redo(back));

  // A new edit after an undo clears the redo history.
  CHECK(d.undo(back));
  d.beginStep(EditKind::Other, back, false);
  d.insert({0, 0}, U">");
  d.endStep(back);
  CHECK(!d.canRedo());
  CHECK(d.buf.allText() == U">abc");
}

static void testBackspaceAndDeleteRuns() {
  Document d;
  d.buf.setText(U"hello world");
  SelState s{};

  // Backspace from the end, five times: one step.
  int col = 11;
  for (int i = 0; i < 5; ++i) {
    d.beginStep(EditKind::Backspace, s, true);
    d.erase({0, col - 1}, {0, col});
    --col;
    d.endStep(s);
  }
  CHECK(d.buf.allText() == U"hello ");
  // Delete at the start, twice: another step.
  for (int i = 0; i < 2; ++i) {
    d.beginStep(EditKind::Delete, s, true);
    d.erase({0, 0}, {0, 1});
    d.endStep(s);
  }
  CHECK(d.buf.allText() == U"llo ");

  SelState back{};
  CHECK(d.undo(back));
  CHECK(d.buf.allText() == U"hello ");
  CHECK(d.undo(back));
  CHECK(d.buf.allText() == U"hello world");
  CHECK(!d.canUndo());
}

static void testSavePointAndMergeBreak() {
  Document d;
  SelState s{};
  d.beginStep(EditKind::Typing, s, true);
  d.insert({0, 0}, U"a");
  d.endStep(s);
  d.markSaved();
  CHECK(!d.modified());

  // Typing after a save must not merge into the saved step, or "modified"
  // would be wrong after one undo.
  d.beginStep(EditKind::Typing, s, true);
  d.insert({0, 1}, U"b");
  d.endStep(s);
  CHECK(d.modified());
  SelState back{};
  CHECK(d.undo(back));
  CHECK(d.buf.allText() == U"a");
  CHECK(!d.modified());
  CHECK(d.undo(back));
  CHECK(d.modified());  // before the save point is modified too
}

static void testEmptyStepLeavesNoTrace() {
  Document d;
  SelState s{};
  d.beginStep(EditKind::Backspace, s, true);
  d.erase({0, 0}, {0, 0});
  d.endStep(s);
  CHECK(!d.canUndo());
  CHECK(!d.modified());
}

static void testFileRoundTrip() {
  const fs::path dir = fs::temp_directory_path() / L"edit-tests";
  fs::create_directories(dir);
  const fs::path file = dir / L"round trip é.txt";

  const std::string original = "line one\nline two\n\x93" "ansi\x94\n";
  {
    std::ofstream f(file, std::ios::binary | std::ios::trunc);
    f << original;
  }
  Document d;
  std::u32string err;
  bool mixed = true;
  CHECK(d.load(file, err, mixed));
  CHECK(!mixed);
  CHECK(d.encoding == Encoding::Ansi);
  CHECK(d.eol == Eol::LF);
  CHECK(d.buf.lineCount() == 4);
  CHECK(d.displayName() == U("round trip é.txt"));

  // Saving twice over the same path checks the rename really replaces.
  bool fell = true;
  CHECK(d.save(file, err, fell));
  CHECK(!fell);
  CHECK(d.save(file, err, fell));
  {
    std::ifstream f(file, std::ios::binary);
    std::string back((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CHECK(back == original);
  }
  CHECK(!fs::exists(dir / L"round trip é.txt.edit-tmp"));

  // Missing files report an error rather than throwing.
  Document missing;
  CHECK(!missing.load(dir / L"does-not-exist.txt", err, mixed));
  CHECK(!err.empty());

  fs::remove_all(dir);
}

int main() {
  testInsertErase();
  testDecodeEncode();
  testUndoMerging();
  testBackspaceAndDeleteRuns();
  testSavePointAndMergeBreak();
  testEmptyStepLeavesNoTrace();
  testFileRoundTrip();
  std::printf("%d checks, %d failed\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
