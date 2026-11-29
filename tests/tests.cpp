// Unit tests for the parts of Edit that don't need a console: the text buffer,
// file encodings and line endings, undo/redo, file name patterns, window
// arrangement (tile, cascade, fitting to a resized terminal), character widths
// and the screen grid, column blocks, views sharing a document, recovery files
// and edit.ini. No framework: each CHECK prints the failing expression and the
// run exits non-zero if any failed.

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "app/config.h"
#include "app/keymap.h"
#include "editor/columns.h"
#include "editor/document.h"
#include "editor/search.h"
#include "editor/syntax.h"
#include "editor/text_buffer.h"
#include "tv/layout.h"
#include "tv/screen.h"
#include "util/utf.h"
#include "util/ini.h"
#include "util/wildcard.h"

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

static void testWildcards() {
  using util::wildcardMatch;
  CHECK(wildcardMatch(U"*.*", U"README"));  // DOS: *.* matches names without a dot too
  CHECK(wildcardMatch(U"*.*", U"a.txt"));
  CHECK(wildcardMatch(U"*.txt", U"Notes.TXT"));
  CHECK(!wildcardMatch(U"*.txt", U"notes.txt.bak"));
  CHECK(wildcardMatch(U"*.cpp;*.h", U"edit.h"));
  CHECK(wildcardMatch(U"*.cpp; *.h", U"edit.cpp"));
  CHECK(!wildcardMatch(U"*.cpp;*.h", U"edit.hpp"));
  CHECK(wildcardMatch(U"te?t.*", U"text.md"));
  CHECK(!wildcardMatch(U"te?t.*", U"tet.md"));
  CHECK(wildcardMatch(U"a*b*c", U"aXXbYYc"));
  CHECK(!wildcardMatch(U"a*b*c", U"aXXbYY"));
  CHECK(wildcardMatch(U"*", U"anything"));
  CHECK(wildcardMatch(U"CAFÉ.*", U"café.txt"));  // Latin-1 letters fold too
  CHECK(util::hasWildcards(U"*.txt") && util::hasWildcards(U"a?.txt") && !util::hasWildcards(U"a.txt"));
}

static bool at(const SearchMatch& m, int l1, int c1, int l2, int c2) {
  return m.a.line == l1 && m.a.col == c1 && m.b.line == l2 && m.b.col == c2;
}

// Tokens as a string, one letter each: . text, K keyword, T type, C comment,
// S string, N number, P preprocessor.
static std::string toks(const std::vector<Tok>& t) {
  std::string s;
  for (Tok k : t) s.push_back(".KTCSNP"[static_cast<int>(k)]);
  return s;
}

static void testSyntax() {
  const Language* cpp = languageFor("x\\main.CPP");
  CHECK(cpp != nullptr && std::u32string(languageName(cpp)) == U"C/C++");
  CHECK(languageFor("notes.txt") == nullptr && std::u32string(languageName(nullptr)) == U"Text");
  CHECK(languageFor("Makefile") != nullptr && languageFor(".gitignore") != nullptr);
  std::vector<Tok> t;

  CHECK(highlightLine(*cpp, U"int x = 42; // hi", 0, t) == 0);
  CHECK(toks(t) == "TTT.....NN..CCCCC");
  CHECK(highlightLine(*cpp, U"return \"a\\\"b\" + 'c';", 0, t) == 0);
  CHECK(toks(t) == "KKKKKK.SSSSSS...SSS.");
  CHECK(highlightLine(*cpp, U"#include <x> // y", 0, t) == 0);
  CHECK(toks(t) == "PPPPPPPPPPPPPCCCC");
  // A block comment carries over to the next line and ends there.
  const std::uint8_t open = highlightLine(*cpp, U"a /* b", 0, t);
  CHECK(open != 0 && toks(t) == "..CCCC");
  CHECK(highlightLine(*cpp, U"c */ if", open, t) == 0);
  CHECK(toks(t) == "CCCC.KK");
  CHECK(highlightLine(*cpp, U"x1 0x1F 1e-5 .5", 0, t) == 0);
  CHECK(toks(t) == "...NNNN.NNNN.NN");

  const Language* py = languageFor("a.py");
  const std::uint8_t tri = highlightLine(*py, U"s = \"\"\"doc", 0, t);
  CHECK(tri != 0 && toks(t) == "....SSSSSS");
  CHECK(highlightLine(*py, U"end\"\"\" # c", tri, t) == 0);
  CHECK(toks(t) == "SSSSSS.CCC");
  CHECK(highlightLine(*py, U"def f(self): return None", 0, t) == 0);
  CHECK(toks(t) == "KKK...TTTT...KKKKKK.KKKK");

  const Language* bat = languageFor("go.cmd");
  CHECK(highlightLine(*bat, U"REM hello", 0, t) == 0 && toks(t) == "CCCCCCCCC");
  CHECK(highlightLine(*bat, U"remark", 0, t) == 0 && toks(t) == "......");
  CHECK(highlightLine(*bat, U"SET x=%PATH%", 0, t) == 0 && toks(t) == "KKK...TTTTTT");

  const Language* ini = languageFor("edit.ini");
  CHECK(highlightLine(*ini, U"[keys]", 0, t) == 0 && toks(t) == "KKKKKK");
  CHECK(highlightLine(*ini, U"tab=4", 0, t) == 0 && toks(t) == "TTT.N");
  CHECK(highlightLine(*ini, U"; note", 0, t) == 0 && toks(t) == "CCCCCC");

  const Language* md = languageFor("README.md");
  CHECK(highlightLine(*md, U"# Title", 0, t) == 0 && toks(t) == "KKKKKKK");
  const std::uint8_t fence = highlightLine(*md, U"```", 0, t);
  CHECK(fence != 0 && highlightLine(*md, U"code", fence, t) == fence && toks(t) == "SSSS");
  CHECK(highlightLine(*md, U"```", fence, t) == 0);

  const Language* xml = languageFor("a.xml");
  CHECK(highlightLine(*xml, U"<a href=\"x\">&amp;</a>", 0, t) == 0);
  CHECK(toks(t) == "KK.TTTT.SSSKNNNNNKKKK");
}

static void testSearch() {
  TextBuffer b;
  b.setText(U"Hello world\nhello again\nHELLO");
  const Pos end = b.endPos();
  Searcher s;
  std::u32string err;
  SearchMatch m;

  CHECK(s.set(U"hello", {}, err));
  CHECK(s.find(b, {0, 0}, {0, 0}, end, false, m) && at(m, 0, 0, 0, 5));
  CHECK(s.find(b, {0, 1}, {0, 0}, end, false, m) && at(m, 1, 0, 1, 5));  // ignores case by default
  CHECK(s.find(b, end, {0, 0}, end, true, m) && at(m, 2, 0, 2, 5));      // backward from the end
  CHECK(s.find(b, {1, 4}, {0, 0}, end, true, m) && at(m, 0, 0, 0, 5));   // backward: must end by `from`
  CHECK(!s.find(b, {0, 1}, {0, 0}, {1, 3}, false, m));                   // range stops short of line 2's match

  CHECK(s.set(U"hello", {true, false, false}, err));
  CHECK(s.find(b, {0, 0}, {0, 0}, end, false, m) && at(m, 1, 0, 1, 5));  // match case

  TextBuffer w;
  w.setText(U"cat concat cat_ cat.");
  CHECK(s.set(U"cat", {false, true, false}, err));
  CHECK(s.find(w, {0, 0}, {0, 0}, w.endPos(), false, m) && at(m, 0, 0, 0, 3));
  CHECK(s.find(w, {0, 1}, {0, 0}, w.endPos(), false, m) && at(m, 0, 16, 0, 19));  // whole words only

  TextBuffer r;
  r.setText(U"name = value\n😀 abc");
  CHECK(s.set(U"(\\w+) = (\\w+)", {false, false, true}, err));
  CHECK(s.find(r, {0, 0}, {0, 0}, r.endPos(), false, m) && at(m, 0, 0, 0, 12));
  CHECK(s.expand(m, U"$2 = $1 ($&) $$5\\t.") == U"value = name (name = value) $5\t.");
  CHECK(s.set(U"abc", {false, false, true}, err));
  CHECK(s.find(r, {0, 0}, {0, 0}, r.endPos(), false, m) && at(m, 1, 2, 1, 5));  // columns count code points
  CHECK(!s.set(U"(", {false, false, true}, err) && !err.empty());              // a bad regex says so
  CHECK(s.set(U"^", {false, false, true}, err));
  CHECK(!s.find(r, {0, 0}, {0, 0}, r.endPos(), false, m));                    // empty matches skipped...
  CHECK(s.find(r, {0, 1}, {0, 0}, r.endPos(), false, m, true) && at(m, 1, 0, 1, 0));  // ...unless asked for
  CHECK(s.expand(m, U"x\\ny") == U"x\ny");

  TextBuffer u;
  u.setText(U"Une ÉCOLE, Ъ");
  CHECK(s.set(U"école", {}, err) && s.find(u, {0, 0}, {0, 0}, u.endPos(), false, m) && at(m, 0, 4, 0, 9));
  CHECK(s.set(U"ъ", {}, err) && s.find(u, {0, 0}, {0, 0}, u.endPos(), false, m));
  CHECK(s.set(U"x", {}, err) && s.expand(m, U"$1\\n") == U"$1\\n");  // plain replacements stay literal
  CHECK(!s.set(U"", {}, err));
}

static bool overlaps(const tv::Rect& a, const tv::Rect& b) {
  return a.x < b.right() && b.x < a.right() && a.y < b.bottom() && b.y < a.bottom();
}

static void testTileAndCascade() {
  const tv::Rect area{0, 1, 80, 23};
  bool allCovered = true, allInside = true, noneOverlap = true, rightCount = true;
  for (int n = 1; n <= 12; ++n) {
    const auto rs = tv::tileRects(area, n);
    rightCount &= static_cast<int>(rs.size()) == n;
    long long cells = 0;
    for (std::size_t i = 0; i < rs.size(); ++i) {
      cells += static_cast<long long>(rs[i].w) * rs[i].h;
      allInside &= rs[i].x >= area.x && rs[i].y >= area.y && rs[i].right() <= area.right() &&
                   rs[i].bottom() <= area.bottom();
      for (std::size_t j = 0; j < i; ++j) noneOverlap &= !overlaps(rs[i], rs[j]);
    }
    allCovered &= cells == 80LL * 23;
  }
  CHECK(rightCount);
  CHECK(allInside);
  CHECK(noneOverlap);
  CHECK(allCovered);
  const auto two = tv::tileRects(area, 2);
  CHECK(two[0].y == two[1].y && two[0].x < two[1].x);  // side by side on a wide screen
  const auto tall = tv::tileRects({0, 0, 60, 60}, 2);
  CHECK(tall[0].x == tall[1].x && tall[0].y < tall[1].y);  // stacked on a tall one
  const auto three = tv::tileRects(area, 3);
  CHECK(three[0].h == 23 && three[1].h + three[2].h == 23);  // one tall on the left, two on the right

  const auto cs = tv::cascadeRects(area, 4);
  CHECK(cs.size() == 4);
  CHECK(cs[0].x == 0 && cs[0].y == 1 && cs[0].w == 80 && cs[0].h == 23);
  CHECK(cs[3].x == 3 && cs[3].y == 4 && cs[3].right() == 80 && cs[3].bottom() == 24);
  const auto many = tv::cascadeRects({0, 0, 30, 10}, 50);
  CHECK(many.back().w >= tv::kMinWinW && many.back().h >= tv::kMinWinH);
}

static void testConfigAndKeys() {
  util::Ini ini;
  ini.parse(U"; note\n[Editor]\nTabSize = 8\n\n[keys]\nF3 = SearchAgain\nCtrl+K X=Exit\n# x\n[keys]\nAlt+Q = None\n");
  CHECK(ini.get(U"editor", U"tabsize") && *ini.get(U"editor", U"tabsize") == U"8");
  CHECK(ini.section(U"KEYS").size() == 3);  // both [keys] sections, any case
  bool b = false;
  CHECK(util::parseBool(U" Yes ", b) && b);
  CHECK(!util::parseBool(U"maybe", b) && b);

  const fs::path dir = fs::temp_directory_path() / L"edit-tests";
  fs::create_directories(dir);
  const fs::path p = dir / L"edit.ini";
  Config c;
  c.tabSize = 2;
  c.useTabs = true;
  c.theme = U"dark";
  c.keys = {{U"F3", U"SearchAgain"}};
  c.addRecent(L"C:\\a\\one.txt");
  c.addRecent(L"C:\\a\\two.txt");
  c.addRecent(L"c:\\A\\ONE.TXT");  // the same file again moves to the top, no duplicate
  CHECK(c.recent.size() == 2 && c.recent[0] == fs::path(L"c:\\A\\ONE.TXT"));
  std::u32string err;
  CHECK(c.save(p, err));
  Config d;
  std::vector<std::u32string> warn;
  CHECK(d.load(p, err, warn) && warn.empty());
  CHECK(d.tabSize == 2 && d.useTabs && d.autoIndent && d.theme == U"dark");
  CHECK(d.keys.size() == 1 && d.keys[0].second == U"SearchAgain" && d.recent.size() == 2);
  std::ofstream(p, std::ios::binary) << "[editor]\r\ntabsize = 99\r\nusetabs = maybe\r\n[display]\r\ntheme = pink\r\n";
  Config e;
  warn.clear();
  CHECK(e.load(p, err, warn) && warn.size() == 3 && e.tabSize == 4 && e.theme == U"classic");
  fs::remove(p);
  Config f;
  warn.clear();
  CHECK(f.load(p, err, warn) && warn.empty() && f.tabSize == 4);  // no file: defaults

  Keymap k;
  std::u32string why;
  bool ext = false;
  tv::KeyEvent f3;
  f3.code = tv::kF3;
  CHECK(k.lookup(f3, Prefix::None, ext) == Cmd::Open);
  CHECK(k.rebind(U"F3", U"SearchAgain", why) && k.lookup(f3, Prefix::None, ext) == Cmd::SearchAgain);
  tv::KeyEvent x;
  x.ch = U'x';
  CHECK(k.rebind(U"Ctrl+K X", U"exit", why) && k.lookup(x, Prefix::CtrlK, ext) == Cmd::Exit);
  tv::KeyEvent csf;
  csf.code = 'F';
  csf.mods = tv::ModCtrl | tv::ModShift;
  CHECK(k.rebind(U"ctrl+shift+f", U"Replace", why) && k.lookup(csf, Prefix::None, ext) == Cmd::Replace);
  tv::KeyEvent cw;
  cw.code = 'W';
  cw.mods = tv::ModCtrl;
  CHECK(k.lookup(cw, Prefix::None, ext) == Cmd::Close);
  CHECK(k.rebind(U"Ctrl+W", U"None", why) && k.lookup(cw, Prefix::None, ext) == Cmd::None);
  CHECK(!k.rebind(U"F13", U"Save", why) && !why.empty());
  CHECK(!k.rebind(U"F2", U"Bogus", why));
  CHECK(!k.rebind(U"Ctrl+K", U"Save", why));
  CHECK(!k.rebind(U"Hyper+S", U"Save", why));
  CHECK(cmdFromName(U"gotomark3") == Cmd::GotoMark3 && cmdName(Cmd::SetMark0) == U"SetMark0");
  CHECK(cmdName(Cmd::MatchBracket) == U"MatchBracket");
  CHECK(cmdFromName(U"columntoggle") == Cmd::ColumnToggle && cmdName(Cmd::NewView) == U"NewView");
  tv::KeyEvent asu;
  asu.code = tv::kUp;
  asu.mods = tv::ModAlt | tv::ModShift;
  CHECK(k.lookup(asu, Prefix::None, ext) == Cmd::ColumnUp);  // not Alt+Up's move-line
  tv::KeyEvent n;
  n.ch = U'n';
  CHECK(k.lookup(n, Prefix::CtrlK, ext) == Cmd::ColumnToggle);
}

static void testFitAndClamp() {
  const tv::Rect oldA{0, 1, 80, 23}, newA{0, 1, 60, 15};
  tv::Rect r = tv::fitToArea(oldA, oldA, newA);  // a full-desktop window follows the desktop
  CHECK(r.x == 0 && r.y == 1 && r.w == 60 && r.h == 15);
  r = tv::fitToArea({50, 5, 30, 10}, oldA, newA);  // slides left to stay on screen
  CHECK(r.x == 30 && r.y == 5 && r.w == 30 && r.h == 10);
  r = tv::fitToArea({10, 2, 70, 20}, oldA, newA);  // too big: shrinks to fit
  CHECK(r.x == 0 && r.y == 1 && r.w == 60 && r.h == 15);
  r = tv::fitToArea({5, 3, 30, 8}, oldA, {0, 1, 120, 40});  // a bigger terminal leaves it alone
  CHECK(r.x == 5 && r.y == 3 && r.w == 30 && r.h == 8);

  r = tv::clampMove({-100, -5, 30, 10}, oldA);  // the title row stays reachable
  CHECK(r.y == 1 && r.x == -24);
  r = tv::clampMove({200, 50, 30, 10}, oldA);
  CHECK(r.x == 74 && r.y == 23);
}

static void testWidths() {
  CHECK(utf::charWidth(U'a') == 1 && utf::charWidth(U'é') == 1 && utf::charWidth(U'─') == 1);
  CHECK(utf::charWidth(U'中') == 2 && utf::charWidth(U'あ') == 2 && utf::charWidth(U'한') == 2);
  CHECK(utf::charWidth(U'Ａ') == 2);              // fullwidth A
  CHECK(utf::charWidth(0x1F600) == 2);           // 😀
  CHECK(utf::charWidth(0x2705) == 2);            // ✅
  CHECK(utf::charWidth(0x2764) == 1);            // ❤ is text-style unless a selector follows
  CHECK(utf::charWidth(0x303F) == 1 && utf::charWidth(0x3000) == 2);  // the CJK half space; the ideographic space
  CHECK(utf::charWidth(0x20000) == 2 && utf::charWidth(0xFF61) == 1);  // CJK extension B; halfwidth katakana
  CHECK(utf::textWidth(U("a中b😀")) == 6);
}

static void testScreenWide() {
  tv::ScreenBuffer sb;
  sb.resize(10, 2);
  const tv::Attr a{0xFFFFFF, 0x0000AA};
  CHECK(sb.text(0, 0, U("a中b"), a) == 4);
  CHECK(sb.at(1, 0).ch == U'中' && sb.at(2, 0).ch == 0 && sb.at(3, 0).ch == U'b');
  sb.put(2, 0, U'x', a);  // over the right half: the left half goes too
  CHECK(sb.at(1, 0).ch == U' ' && sb.at(2, 0).ch == U'x');
  sb.text(4, 0, U("中"), a);
  sb.put(4, 0, U'y', a);  // over the left half: the right half goes
  CHECK(sb.at(4, 0).ch == U'y' && sb.at(5, 0).ch == U' ');
  sb.put(9, 0, U'中', a);  // no room for the right half on screen
  CHECK(sb.at(9, 0).ch == U' ');
  sb.text(0, 1, U("中中中"), a);
  sb.setClip({0, 1, 3, 1});
  sb.put(2, 1, U'中', a);  // the right half would be outside the clip
  // ...and the wide char it was drawn over loses its right half, even outside the clip.
  CHECK(sb.at(2, 1).ch == U' ' && sb.at(3, 1).ch == U' ' && sb.at(4, 1).ch == U'中');
  sb.resetClip();
  sb.text(0, 1, U("中中中"), a);
  sb.fill({1, 1, 2, 1}, U'.', a);  // cuts both the first and the second wide char
  CHECK(sb.at(0, 1).ch == U' ' && sb.at(1, 1).ch == U'.' && sb.at(2, 1).ch == U'.' && sb.at(3, 1).ch == U' ');
  CHECK(sb.at(4, 1).ch == U'中' && sb.at(5, 1).ch == 0);
  CHECK(sb.text(0, 1, U("ab中"), a, 3) == 2);  // a wide char that won't fit in maxW isn't drawn
  CHECK(tv::hotTextWidth(U("~中~文")) == 4);
  sb.put(0, 0, 0, a);  // a NUL in the text shows as a dot, never as a half-cell marker
  CHECK(sb.at(0, 0).ch == U'·');
}

static void testColumns() {
  // Visual columns with tabs (4) and wide characters.
  const std::u32string s = U("a\tb中c");
  CHECK(visualCol(s, 1, 4) == 1 && visualCol(s, 2, 4) == 4 && visualCol(s, 4, 4) == 7 && visualCol(s, 5, 4) == 8);
  CHECK(colAtVisual(s, 2, 4) == 1 && colAtVisual(s, 5, 4) == 3 && colAtVisual(s, 6, 4) == 3 && colAtVisual(s, 99, 4) == 5);
  CHECK(colAtOrAfterVisual(s, 2, 4) == 2 && colAtOrAfterVisual(s, 6, 4) == 4 && colAtOrAfterVisual(s, 99, 4) == 5);

  TextBuffer b;
  b.setText(U"abcdef\nab\n\n0123456789");
  const ColumnRect r{0, 3, 1, 4};  // cells 1..3 of every line
  const auto spans = columnSpans(b, r, 4);
  CHECK(spans.size() == 4 && spans[0].c1 == 1 && spans[0].c2 == 4 && spans[1].c1 == 1 && spans[1].c2 == 2 &&
        spans[2].c1 == 0 && spans[2].c2 == 0);
  const auto lines = columnCopy(b, r, 4);
  CHECK(lines.size() == 4 && lines[0] == U"bcd" && lines[1] == U"b  " && lines[2] == U"   " && lines[3] == U"123");
  CHECK(columnPlainText(b, r, 4) == U"bcd\nb\n\n123");

  // A wide character straddling the left edge is left out; the rest keeps its place.
  TextBuffer w;
  w.setText(U("中ab"));
  CHECK(columnCopy(w, {0, 0, 1, 4}, 4)[0] == U" ab");

  // Paste: into the middle, past short lines (padded), and past the end of the file.
  auto apply = [](TextBuffer& t, const std::vector<ColumnInsert>& plan) {
    for (const ColumnInsert& in : plan) t.insert(in.at, in.text);
  };
  TextBuffer p;
  p.setText(U"0123456\nxy\nlong line here");
  apply(p, columnPastePlan(p, 0, 3, {U"AB", U"CD", U"EF", U"GH"}, 4));
  CHECK(p.allText() == U"012AB3456\nxy CD\nlonEFg line here\n   GH");
  TextBuffer q;
  q.setText(U"abc\nabc");
  apply(q, columnPastePlan(q, 0, 3, {U"X ", U"Y "}, 4));
  CHECK(q.allText() == U"abcX\nabcY");  // no trailing spaces left at the end of a line
  TextBuffer e;
  apply(e, columnPastePlan(e, 0, 2, {U"a", U"b"}, 4));
  CHECK(e.allText() == U"  a\n  b");
}

// Records what a view would be told.
struct Recorder : DocObserver {
  std::vector<std::string> log;
  void textInserted(Pos at, Pos end) override {
    log.push_back("+" + std::to_string(at.line) + "." + std::to_string(at.col) + "-" + std::to_string(end.line) + "." +
                  std::to_string(end.col));
  }
  void textErased(Pos a, Pos b) override {
    log.push_back("-" + std::to_string(a.line) + "." + std::to_string(a.col) + "-" + std::to_string(b.line) + "." +
                  std::to_string(b.col));
  }
};

static void testObservers() {
  Document d;
  Recorder me, other;
  d.attach(&me);
  d.attach(&other);
  d.attach(&other);  // twice is once
  CHECK(d.observerCount() == 2);
  SelState s{};
  d.beginStep(EditKind::Other, s, false);
  d.insert({0, 0}, U"ab\ncd", &me);  // `me` made the change: only the other view hears of it
  d.erase({0, 1}, {1, 1}, &me);
  d.endStep(s);
  CHECK(me.log.empty());
  CHECK(other.log.size() == 2 && other.log[0] == "+0.0-1.2" && other.log[1] == "-0.1-1.1");
  CHECK(d.buf.allText() == U"ad");
  other.log.clear();
  CHECK(d.undo(s));  // undo and redo tell everyone, in the order they happen
  CHECK(me.log.size() == 2 && me.log[0] == "+0.1-1.1" && me.log[1] == "-0.0-1.2");
  CHECK(other.log == me.log);
  me.log.clear();
  CHECK(d.redo(s) && me.log.size() == 2 && me.log[0] == "+0.0-1.2" && d.buf.allText() == U"ad");
  d.detach(&other);
  d.detach(&me);
  CHECK(d.observerCount() == 0);

  Document clip;
  clip.specialName = U"Clipboard";
  CHECK(clip.special() && !clip.untitled() && clip.displayName() == U"Clipboard");
}

static void testRecovery() {
  const fs::path dir = fs::temp_directory_path() / L"edit-tests";
  fs::create_directories(dir);
  const fs::path file = dir / L"notes é.txt";
  CHECK(Document::recoveryPathFor(file) == dir / L"notes é.txt.edit-recover");
  Document d;
  d.buf.setText(U("café\nline two"));
  d.encoding = Encoding::Ansi;
  d.eol = Eol::LF;
  std::u32string err;
  const fs::path rec = Document::recoveryPathFor(file);
  CHECK(d.writeRecovery(rec, err));
  {
    std::ifstream f(rec, std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CHECK(bytes == "caf\xE9\nline two");  // written as save() would write it
  }
  std::u32string back;
  CHECK(Document::readRecovery(rec, back, err) && back == U("café\nline two"));
  CHECK(!Document::readRecovery(dir / L"missing.edit-recover", back, err) && !err.empty());
  fs::remove_all(dir);
}

static void testSessionConfig() {
  const fs::path dir = fs::temp_directory_path() / L"edit-tests";
  fs::create_directories(dir);
  const fs::path p = dir / L"edit.ini";
  Config c;
  c.sessionW = 120;
  c.sessionH = 40;
  Config::SessionWindow a;
  a.file = L"C:\\work\\a, b.txt";  // a comma in the name survives
  a.x = -3;
  a.y = 2;
  a.w = 60;
  a.h = 20;
  a.zoomed = true;
  a.line = 41;
  a.col = 7;
  a.top = 30;
  c.session = {a, a};
  c.session[1].file = L"C:\\work\\c.txt";
  std::u32string err;
  CHECK(c.save(p, err));
  Config d;
  std::vector<std::u32string> warn;
  CHECK(d.load(p, err, warn) && warn.empty());
  CHECK(d.restoreSession && d.sessionW == 120 && d.sessionH == 40 && d.session.size() == 2);
  if (d.session.size() == 2) {
    const Config::SessionWindow& s = d.session[0];
    CHECK(s.file == fs::path(L"C:\\work\\a, b.txt") && s.x == -3 && s.y == 2 && s.w == 60 && s.h == 20 && s.zoomed &&
          s.line == 41 && s.col == 7 && s.top == 30);
    CHECK(d.session[1].file == fs::path(L"C:\\work\\c.txt"));
  }
  std::ofstream(p, std::ios::binary) << "[session]\r\nrestore = no\r\nwindow = 1,2,3\r\nwindow = 0,1,80,23,0,0,0,0,C:\\x.txt\r\n";
  Config e;
  warn.clear();
  CHECK(e.load(p, err, warn) && !e.restoreSession && e.session.size() == 1 && warn.size() == 1);
  fs::remove_all(dir);
}

int main() {
  testWidths();
  testScreenWide();
  testColumns();
  testObservers();
  testRecovery();
  testSessionConfig();
  testInsertErase();
  testDecodeEncode();
  testUndoMerging();
  testBackspaceAndDeleteRuns();
  testSavePointAndMergeBreak();
  testEmptyStepLeavesNoTrace();
  testFileRoundTrip();
  testSearch();
  testSyntax();
  testWildcards();
  testTileAndCascade();
  testFitAndClamp();
  testConfigAndKeys();
  std::printf("%d checks, %d failed\n", g_checks, g_failures);
  return g_failures == 0 ? 0 : 1;
}
