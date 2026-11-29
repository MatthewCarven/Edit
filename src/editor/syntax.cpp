#include "editor/syntax.h"

#include <algorithm>
#include <string>
#include <unordered_set>

#include "editor/text_buffer.h"

enum class Special { None, Ini, Markdown, Markup, Batch };

struct Language {
  const char32_t* name;
  std::vector<std::u32string> names;  // ".cpp" extensions, or whole file names ("makefile"), lowercase
  std::u32string line1, line2;        // line comment markers
  std::u32string blockOpen, blockClose;
  std::u32string quotes;              // characters that open a string
  bool escapes = true;                // backslash escapes inside strings
  bool triple = false;                // Python's """ and ''' strings
  bool hashPreproc = false;           // a line starting with # is a preprocessor line
  bool caseless = false;              // keywords in any case
  bool commentsAtStart = false;       // line comments only at the start of a line
  Special special = Special::None;
  std::unordered_set<std::u32string> keywords, types;
};

namespace {

// Carried from line to line.
enum : std::uint8_t { kNormal = 0, kBlockComment = 1, kTriple2 = 2, kTriple1 = 3, kRunOn = 4 };

std::unordered_set<std::u32string> words(const char* list) {
  std::unordered_set<std::u32string> out;
  std::u32string w;
  for (const char* p = list;; ++p) {
    if (*p == ' ' || *p == '\0') {
      if (!w.empty()) out.insert(w);
      w.clear();
      if (*p == '\0') break;
    } else {
      w.push_back(static_cast<char32_t>(*p));
    }
  }
  return out;
}

std::u32string lower(std::u32string s) {
  for (char32_t& c : s) {
    if (c >= U'A' && c <= U'Z') c += 32;
  }
  return s;
}

bool isDigit(char32_t c) { return c >= U'0' && c <= U'9'; }

std::vector<Language> makeLanguages() {
  std::vector<Language> v;
  auto add = [&](Language l) { v.push_back(std::move(l)); };
  const std::u32string cq = U"\"'";

  {
    Language l{U"C/C++", {U".c", U".h", U".cpp", U".hpp", U".cc", U".cxx", U".hh", U".hxx", U".inl", U".ino"},
               U"//", U"", U"/*", U"*/", cq};
    l.hashPreproc = true;
    l.keywords = words(
        "alignas alignof asm auto break case catch class concept const consteval constexpr constinit const_cast "
        "continue co_await co_return co_yield decltype default delete do dynamic_cast else enum explicit export "
        "extern false final for friend goto if inline mutable namespace new noexcept nullptr operator override "
        "private protected public register reinterpret_cast requires return sizeof static static_assert "
        "static_cast struct switch template this thread_local throw true try typedef typeid typename union using "
        "virtual volatile while");
    l.types = words(
        "bool char char8_t char16_t char32_t double float int long short signed unsigned void wchar_t size_t "
        "ptrdiff_t int8_t int16_t int32_t int64_t uint8_t uint16_t uint32_t uint64_t intptr_t uintptr_t std "
        "string u32string wstring string_view vector map unordered_map set array unique_ptr shared_ptr");
    add(std::move(l));
  }
  {
    Language l{U"C#", {U".cs", U".csx"}, U"//", U"", U"/*", U"*/", cq};
    l.hashPreproc = true;
    l.keywords = words(
        "abstract as async await base break case catch checked class const continue default delegate do else "
        "enum event explicit extern false finally fixed for foreach get goto if implicit in init interface "
        "internal is lock namespace new null operator out override params private protected public readonly "
        "record ref return sealed set sizeof stackalloc static struct switch this throw true try typeof "
        "unchecked unsafe using var virtual volatile when where while with yield");
    l.types = words(
        "bool byte char decimal double dynamic float int long nint nuint object sbyte short string uint ulong "
        "ushort void String List Dictionary Task");
    add(std::move(l));
  }
  {
    Language l{U"Java", {U".java"}, U"//", U"", U"/*", U"*/", cq};
    l.keywords = words(
        "abstract assert break case catch class const continue default do else enum extends false final finally "
        "for goto if implements import instanceof interface native new null package private protected public "
        "record return static strictfp super switch synchronized this throw throws transient true try var "
        "volatile while yield");
    l.types = words("boolean byte char double float int long short void String Object Integer List Map");
    add(std::move(l));
  }
  {
    Language l{U"JavaScript", {U".js", U".mjs", U".cjs", U".jsx", U".ts", U".tsx", U".mts"},
               U"//", U"", U"/*", U"*/", U"\"'`"};
    l.keywords = words(
        "abstract as async await break case catch class const continue debugger declare default delete do else "
        "enum export extends false finally for from function if implements import in instanceof interface let "
        "namespace new null of private protected public readonly return static super switch this throw true try "
        "type typeof undefined var void while with yield");
    l.types = words("any bigint boolean never number object string symbol unknown Array Map Promise Set");
    add(std::move(l));
  }
  {
    Language l{U"Python", {U".py", U".pyw", U".pyi"}, U"#", U"", U"", U"", cq};
    l.triple = true;
    l.keywords = words(
        "and as assert async await break case class continue def del elif else except False finally for from "
        "global if import in is lambda match None nonlocal not or pass raise return True try while with yield");
    l.types = words("bool bytes cls dict float int len list object print range self set str tuple");
    add(std::move(l));
  }
  {
    Language l{U"Rust", {U".rs"}, U"//", U"", U"/*", U"*/", U"\""};
    l.keywords = words(
        "as async await break const continue crate dyn else enum extern false fn for if impl in let loop match "
        "mod move mut pub ref return self Self static struct super trait true type unsafe use where while");
    l.types = words(
        "bool char f32 f64 i8 i16 i32 i64 i128 isize str u8 u16 u32 u64 u128 usize Box Option Result String Vec");
    add(std::move(l));
  }
  {
    Language l{U"Go", {U".go"}, U"//", U"", U"/*", U"*/", U"\"'`"};
    l.keywords = words(
        "break case chan const continue default defer else fallthrough false for func go goto if import "
        "interface iota map nil package range return select struct switch true type var");
    l.types = words(
        "any bool byte complex64 complex128 error float32 float64 int int8 int16 int32 int64 rune string uint "
        "uint8 uint16 uint32 uint64 uintptr");
    add(std::move(l));
  }
  {
    Language l{U"JSON", {U".json", U".jsonc", U".json5"}, U"//", U"", U"/*", U"*/", U"\""};
    l.keywords = words("true false null");
    add(std::move(l));
  }
  {
    Language l{U"INI",
               {U".ini", U".cfg", U".conf", U".toml", U".inf", U".reg", U".properties", U".editorconfig",
                U".gitconfig", U".gitattributes", U".gitignore"},
               U";", U"#", U"", U"", U"\""};
    l.commentsAtStart = true;
    l.special = Special::Ini;
    l.keywords = words("true false yes no on off");
    add(std::move(l));
  }
  {
    Language l{U"Batch", {U".bat", U".cmd"}, U"", U"", U"", U"", U"\""};
    l.escapes = false;
    l.caseless = true;
    l.special = Special::Batch;
    l.keywords = words(
        "call cd choice cls copy defined del do echo else endlocal enableextensions enabledelayedexpansion equ "
        "errorlevel exist exit find findstr for geq goto gtr if in leq lss md mkdir move neq not nul off on "
        "pause popd pushd rd ren rmdir set setlocal shift start title type where");
    add(std::move(l));
  }
  {
    Language l{U"PowerShell", {U".ps1", U".psm1", U".psd1"}, U"#", U"", U"<#", U"#>", cq};
    l.escapes = false;
    l.caseless = true;
    l.keywords = words(
        "begin break catch class continue data do dynamicparam else elseif end enum exit false filter finally "
        "for foreach function if in null param process return switch throw trap true try until using while");
    add(std::move(l));
  }
  {
    Language l{U"Shell", {U".sh", U".bash", U".zsh"}, U"#", U"", U"", U"", cq};
    l.keywords = words(
        "break case continue do done echo elif else esac exit export false fi for function if in local printf "
        "read readonly return shift source then true unset until while");
    add(std::move(l));
  }
  {
    Language l{U"SQL", {U".sql"}, U"--", U"", U"/*", U"*/", U"'\""};
    l.caseless = true;
    l.keywords = words(
        "add all alter and as asc begin between by case check column commit create default delete desc distinct "
        "drop else end exists foreign from full group having in index inner insert into is join key left like "
        "limit not null offset on or order outer primary references returning right rollback select set table "
        "then transaction union unique update values view when where with");
    l.types = words(
        "bigint blob boolean char date decimal double float int integer numeric real smallint text time "
        "timestamp varchar");
    add(std::move(l));
  }
  {
    Language l{U"Markdown", {U".md", U".markdown"}, U"", U"", U"", U"", U""};
    l.special = Special::Markdown;
    add(std::move(l));
  }
  {
    Language l{U"XML/HTML",
               {U".xml", U".html", U".htm", U".xhtml", U".svg", U".xaml", U".csproj", U".vcxproj", U".props",
                U".targets", U".resx", U".manifest"},
               U"", U"", U"<!--", U"-->", cq};
    l.escapes = false;
    l.special = Special::Markup;
    add(std::move(l));
  }
  {
    Language l{U"Makefile", {U"makefile", U"gnumakefile", U".mk", U".mak"}, U"#", U"", U"", U"", cq};
    l.keywords = words("define else endef endif export ifdef ifeq ifndef ifneq include override");
    add(std::move(l));
  }
  return v;
}

const std::vector<Language>& languages() {
  static const std::vector<Language> all = makeLanguages();
  return all;
}

}  // namespace

const Language* languageFor(const std::filesystem::path& p) {
  if (p.empty()) return nullptr;
  const std::u32string name = lower(p.filename().u32string());
  const std::u32string ext = lower(p.extension().u32string());
  for (const Language& l : languages()) {
    for (const std::u32string& n : l.names) {
      if (n[0] == U'.' ? (n == ext || n == name) : n == name) return &l;
    }
  }
  return nullptr;
}

const char32_t* languageName(const Language* lang) { return lang ? lang->name : U"Text"; }

std::uint8_t highlightLine(const Language& L, std::u32string_view s, std::uint8_t state, std::vector<Tok>& out) {
  const int n = static_cast<int>(s.size());
  out.assign(static_cast<std::size_t>(n), Tok::Text);
  auto mark = [&](int a, int b, Tok t) {
    for (int k = std::max(a, 0); k < std::min(b, n); ++k) out[static_cast<std::size_t>(k)] = t;
  };
  auto at = [&](int pos, std::u32string_view m) {
    return !m.empty() && pos + static_cast<int>(m.size()) <= n && s.substr(static_cast<std::size_t>(pos), m.size()) == m;
  };
  auto find = [&](std::u32string_view m, int from) {
    const std::size_t f = s.find(m, static_cast<std::size_t>(std::min(from, n)));
    return f == std::u32string_view::npos ? -1 : static_cast<int>(f);
  };
  int fns = 0;  // first non-space column
  while (fns < n && (s[static_cast<std::size_t>(fns)] == U' ' || s[static_cast<std::size_t>(fns)] == U'\t')) ++fns;

  // Markdown is line-shaped: headings, quotes, list markers, `code` and fences.
  if (L.special == Special::Markdown) {
    const bool fence = at(fns, U"```") || at(fns, U"~~~");
    if (state == kRunOn) {
      mark(0, n, Tok::String);
      return fence ? kNormal : kRunOn;
    }
    if (fence) {
      mark(0, n, Tok::String);
      return kRunOn;
    }
    if (fns < n && s[static_cast<std::size_t>(fns)] == U'#') {
      mark(0, n, Tok::Keyword);
      return kNormal;
    }
    if (fns < n && s[static_cast<std::size_t>(fns)] == U'>') {
      mark(0, n, Tok::Comment);
      return kNormal;
    }
    if (fns + 1 < n && (s[static_cast<std::size_t>(fns)] == U'-' || s[static_cast<std::size_t>(fns)] == U'*' ||
                        s[static_cast<std::size_t>(fns)] == U'+') &&
        s[static_cast<std::size_t>(fns) + 1] == U' ') {
      mark(fns, fns + 1, Tok::Keyword);
    }
    for (int i = 0; i < n; ++i) {
      if (s[static_cast<std::size_t>(i)] != U'`') continue;
      const int e = find(U"`", i + 1);
      if (e < 0) break;
      mark(i, e + 1, Tok::String);
      i = e;
    }
    return kNormal;
  }

  int i = 0;
  // Finish whatever the line above left open.
  if (state == kBlockComment) {
    const int e = find(L.blockClose, 0);
    if (e < 0) {
      mark(0, n, Tok::Comment);
      return kBlockComment;
    }
    i = e + static_cast<int>(L.blockClose.size());
    mark(0, i, Tok::Comment);
  } else if (state == kTriple2 || state == kTriple1) {
    const int e = find(state == kTriple2 ? U"\"\"\"" : U"'''", 0);
    if (e < 0) {
      mark(0, n, Tok::String);
      return state;
    }
    i = e + 3;
    mark(0, i, Tok::String);
  } else if (state == kRunOn) {
    int e = 0;
    while (e < n && s[static_cast<std::size_t>(e)] != U'`') e += (L.escapes && s[static_cast<std::size_t>(e)] == U'\\') ? 2 : 1;
    if (e >= n) {
      mark(0, n, Tok::String);
      return kRunOn;
    }
    i = e + 1;
    mark(0, i, Tok::String);
  }

  // Whole-line forms.
  if (L.special == Special::Batch && i == 0) {
    const std::u32string first = lower(std::u32string(s.substr(static_cast<std::size_t>(fns), 4)));
    const bool rem = first.size() >= 3 && first.compare(0, 3, U"rem") == 0 && (first.size() == 3 || !isWordChar(first[3]));
    if (at(fns, U"::") || rem) {
      mark(fns, n, Tok::Comment);
      return kNormal;
    }
    if (fns < n && s[static_cast<std::size_t>(fns)] == U':') {
      mark(fns, n, Tok::Keyword);  // a label
      return kNormal;
    }
  }
  if (L.special == Special::Ini && i == 0 && fns < n) {
    const char32_t c0 = s[static_cast<std::size_t>(fns)];
    if (c0 == U';' || c0 == U'#') {
      mark(fns, n, Tok::Comment);
      return kNormal;
    }
    if (c0 == U'[') {
      const int e = find(U"]", fns);
      mark(fns, e < 0 ? n : e + 1, Tok::Keyword);
      i = e < 0 ? n : e + 1;
    } else {
      const int eq = find(U"=", fns);
      if (eq > fns) {
        mark(fns, eq, Tok::Type);
        i = eq + 1;
      }
    }
  }

  const bool preproc = L.hashPreproc && fns < n && s[static_cast<std::size_t>(fns)] == U'#';
  const Tok plain = preproc ? Tok::Preproc : Tok::Text;
  bool inTag = false;
  while (i < n) {
    const char32_t c = s[static_cast<std::size_t>(i)];
    if (at(i, L.blockOpen)) {
      const int e = find(L.blockClose, i + static_cast<int>(L.blockOpen.size()));
      if (e < 0) {
        mark(i, n, Tok::Comment);
        return kBlockComment;
      }
      const int end = e + static_cast<int>(L.blockClose.size());
      mark(i, end, Tok::Comment);
      i = end;
      continue;
    }
    if ((at(i, L.line1) || at(i, L.line2)) && (!L.commentsAtStart || i == fns)) {
      mark(i, n, Tok::Comment);
      return kNormal;
    }
    if (L.special == Special::Markup) {
      if (c == U'<') {
        int k = i + 1;
        if (k < n && (s[static_cast<std::size_t>(k)] == U'/' || s[static_cast<std::size_t>(k)] == U'?' ||
                      s[static_cast<std::size_t>(k)] == U'!')) {
          ++k;
        }
        while (k < n && (isWordChar(s[static_cast<std::size_t>(k)]) || s[static_cast<std::size_t>(k)] == U'-' ||
                         s[static_cast<std::size_t>(k)] == U':' || s[static_cast<std::size_t>(k)] == U'.')) {
          ++k;
        }
        mark(i, k, Tok::Keyword);
        inTag = true;
        i = k;
        continue;
      }
      if (!inTag) {
        if (c == U'&') {  // an entity: &amp;
          const int e = find(U";", i);
          if (e > i && e - i < 10) {
            mark(i, e + 1, Tok::Number);
            i = e + 1;
            continue;
          }
        }
        ++i;
        continue;
      }
      if (c == U'>' || (c == U'/' && i + 1 < n && s[static_cast<std::size_t>(i) + 1] == U'>')) {
        const int k = c == U'>' ? i + 1 : i + 2;
        mark(i, k, Tok::Keyword);
        inTag = false;
        i = k;
        continue;
      }
      if (isWordChar(c)) {  // an attribute name
        int k = i;
        while (k < n && (isWordChar(s[static_cast<std::size_t>(k)]) || s[static_cast<std::size_t>(k)] == U'-' ||
                         s[static_cast<std::size_t>(k)] == U':')) {
          ++k;
        }
        mark(i, k, Tok::Type);
        i = k;
        continue;
      }
    }
    if (L.special == Special::Batch && c == U'%') {  // %VAR%, %1, %~dp0
      int e = i + 1;
      if (e < n && (isDigit(s[static_cast<std::size_t>(e)]) || s[static_cast<std::size_t>(e)] == U'~')) {
        while (e < n && (isWordChar(s[static_cast<std::size_t>(e)]) || s[static_cast<std::size_t>(e)] == U'~')) ++e;
      } else {
        e = find(U"%", i + 1);
        e = e < 0 ? i + 1 : e + 1;
      }
      mark(i, e, Tok::Type);
      i = e;
      continue;
    }
    if (L.triple && (c == U'"' || c == U'\'') && i + 2 < n && s[static_cast<std::size_t>(i) + 1] == c &&
        s[static_cast<std::size_t>(i) + 2] == c) {
      const int e = find(c == U'"' ? U"\"\"\"" : U"'''", i + 3);
      if (e < 0) {
        mark(i, n, Tok::String);
        return c == U'"' ? kTriple2 : kTriple1;
      }
      mark(i, e + 3, Tok::String);
      i = e + 3;
      continue;
    }
    if (L.quotes.find(c) != std::u32string::npos) {
      int j = i + 1;
      bool closed = false;
      while (j < n) {
        const char32_t d = s[static_cast<std::size_t>(j)];
        if (L.escapes && d == U'\\') {
          j += 2;
          continue;
        }
        ++j;
        if (d == c) {
          closed = true;
          break;
        }
      }
      mark(i, j, Tok::String);
      if (!closed && c == U'`') return kRunOn;  // template / raw strings run on
      i = std::min(j, n);
      continue;
    }
    if ((isDigit(c) || (c == U'.' && i + 1 < n && isDigit(s[static_cast<std::size_t>(i) + 1]))) &&
        (i == 0 || !isWordChar(s[static_cast<std::size_t>(i) - 1]))) {
      const bool hex = c == U'0' && i + 1 < n && (s[static_cast<std::size_t>(i) + 1] == U'x' || s[static_cast<std::size_t>(i) + 1] == U'X');
      int j = i + 1;
      while (j < n) {
        const char32_t d = s[static_cast<std::size_t>(j)];
        const char32_t prev = s[static_cast<std::size_t>(j) - 1];
        if (isWordChar(d) || d == U'.' || d == U'\'') {
          ++j;
        } else if ((d == U'+' || d == U'-') && (prev == U'e' || prev == U'E') && !hex) {
          ++j;
        } else {
          break;
        }
      }
      mark(i, j, Tok::Number);
      i = j;
      continue;
    }
    if (isWordChar(c)) {
      int j = i;
      while (j < n && isWordChar(s[static_cast<std::size_t>(j)])) ++j;
      Tok t = plain;
      if (!preproc) {
        std::u32string w(s.substr(static_cast<std::size_t>(i), static_cast<std::size_t>(j - i)));
        if (L.caseless) w = lower(w);
        if (L.keywords.count(w)) {
          t = Tok::Keyword;
        } else if (L.types.count(w)) {
          t = Tok::Type;
        }
      }
      mark(i, j, t);
      i = j;
      continue;
    }
    out[static_cast<std::size_t>(i)] = plain;
    ++i;
  }
  return kNormal;
}
