// End-to-end tests for Edit. Runs edit.exe inside a Windows pseudo console
// (ConPTY, what Windows Terminal itself uses), types at it, renders what it
// draws into a grid of cells, and checks the files it saves byte for byte.
// Nothing appears on screen. Snapshots of the grid go to <outdir> as text and
// as one HTML page with the real colours.
//
//   ptydrive.exe <path to edit.exe> <outdir>

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "util/utf.h"

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------
// A small VT terminal: enough of the sequences ConPTY sends to rebuild the
// screen it is showing.

struct Term {
  struct Cell {
    char32_t ch = U' ';
    std::uint32_t fg = 0xAAAAAA;
    std::uint32_t bg = 0x000000;
  };
  int w, h;
  std::vector<Cell> cells;
  int cx = 0, cy = 0;
  int savedX = 0, savedY = 0;
  bool wrapPending = false;
  std::uint32_t fg = 0xAAAAAA, bg = 0x000000;
  bool cursorVisible = true;

  enum class St { Ground, Esc, EscSkip, Csi, Osc, OscEsc } st = St::Ground;
  std::string params;
  std::string utf8;
  int utf8Need = 0;

  Term(int w_, int h_) : w(w_), h(h_), cells(static_cast<std::size_t>(w_) * h_) {}

  Cell& at(int x, int y) { return cells[static_cast<std::size_t>(y) * w + x]; }
  const Cell& at(int x, int y) const { return cells[static_cast<std::size_t>(y) * w + x]; }

  void scrollUp() {
    cells.erase(cells.begin(), cells.begin() + w);
    cells.resize(static_cast<std::size_t>(w) * h);
  }

  void lineFeed() {
    if (cy + 1 >= h) {
      scrollUp();
    } else {
      ++cy;
    }
  }

  void put(char32_t c) {
    if (wrapPending) {
      cx = 0;
      lineFeed();
      wrapPending = false;
    }
    Cell& cell = at(cx, cy);
    cell.ch = c;
    cell.fg = fg;
    cell.bg = bg;
    if (cx + 1 >= w) {
      wrapPending = true;
    } else {
      ++cx;
    }
  }

  std::vector<int> nums(int defaultValue) const {
    std::vector<int> out;
    std::string cur;
    std::string p = params;
    while (!p.empty() && (p[0] == '?' || p[0] == '<' || p[0] == '=' || p[0] == '>')) p.erase(0, 1);
    for (char c : p + ";") {
      if (c == ';' || c == ':') {
        out.push_back(cur.empty() ? defaultValue : std::atoi(cur.c_str()));
        cur.clear();
      } else if (c >= '0' && c <= '9') {
        cur.push_back(c);
      }
    }
    return out;
  }

  static std::uint32_t basic(int i) {
    static const std::uint32_t pal[16] = {0x0C0C0C, 0xC50F1F, 0x13A10E, 0xC19C00, 0x0037DA, 0x881798,
                                          0x3A96DD, 0xCCCCCC, 0x767676, 0xE74856, 0x16C60C, 0xF9F1A5,
                                          0x3B78FF, 0xB4009E, 0x61D6D6, 0xF2F2F2};
    return pal[i & 15];
  }

  void sgr() {
    std::vector<int> n = nums(0);
    for (std::size_t i = 0; i < n.size(); ++i) {
      const int v = n[i];
      if (v == 0) {
        fg = 0xAAAAAA;
        bg = 0x000000;
      } else if ((v == 38 || v == 48) && i + 4 < n.size() && n[i + 1] == 2) {
        const std::uint32_t rgb = (std::uint32_t(n[i + 2]) << 16) | (std::uint32_t(n[i + 3]) << 8) | std::uint32_t(n[i + 4]);
        (v == 38 ? fg : bg) = rgb;
        i += 4;
      } else if ((v == 38 || v == 48) && i + 2 < n.size() && n[i + 1] == 5) {
        (v == 38 ? fg : bg) = basic(n[i + 2]);
        i += 2;
      } else if (v == 39) {
        fg = 0xAAAAAA;
      } else if (v == 49) {
        bg = 0x000000;
      } else if (v >= 30 && v <= 37) {
        fg = basic(v - 30);
      } else if (v >= 90 && v <= 97) {
        fg = basic(v - 90 + 8);
      } else if (v >= 40 && v <= 47) {
        bg = basic(v - 40);
      } else if (v >= 100 && v <= 107) {
        bg = basic(v - 100 + 8);
      }
    }
  }

  void erase(int x0, int y0, int x1, int y1) {  // inclusive start, exclusive end, row-major
    for (int y = y0; y <= y1 && y < h; ++y) {
      const int a = y == y0 ? x0 : 0;
      const int b = y == y1 ? x1 : w;
      for (int x = std::max(0, a); x < std::min(w, b); ++x) at(x, y) = Cell{U' ', fg, bg};
    }
  }

  void csi(char final) {
    const bool priv = !params.empty() && params[0] == '?';
    std::vector<int> n = nums(-1);
    auto arg = [&](std::size_t i, int def) { return i < n.size() && n[i] >= 0 ? n[i] : def; };
    // Only cursor movement cancels a pending wrap: a colour change at the end
    // of a row must not pull the next row's first character back onto it.
    if (std::string_view("HfABCDGdsu").find(final) != std::string_view::npos) wrapPending = false;
    switch (final) {
      case 'H':
      case 'f':
        cy = std::clamp(arg(0, 1) - 1, 0, h - 1);
        cx = std::clamp(arg(1, 1) - 1, 0, w - 1);
        break;
      case 'A': cy = std::max(0, cy - arg(0, 1)); break;
      case 'B': cy = std::min(h - 1, cy + arg(0, 1)); break;
      case 'C': cx = std::min(w - 1, cx + arg(0, 1)); break;
      case 'D': cx = std::max(0, cx - arg(0, 1)); break;
      case 'G': cx = std::clamp(arg(0, 1) - 1, 0, w - 1); break;
      case 'd': cy = std::clamp(arg(0, 1) - 1, 0, h - 1); break;
      case 'K': {
        const int m = arg(0, 0);
        if (m == 0) erase(cx, cy, w, cy);
        else if (m == 1) erase(0, cy, cx + 1, cy);
        else erase(0, cy, w, cy);
        break;
      }
      case 'J': {
        const int m = arg(0, 0);
        if (m == 0) erase(cx, cy, w, h - 1);
        else if (m == 1) erase(0, 0, cx + 1, cy);
        else erase(0, 0, w, h - 1);
        break;
      }
      case 'X': erase(cx, cy, cx + arg(0, 1), cy); break;
      case 'P': {
        const int k = arg(0, 1);
        for (int x = cx; x < w; ++x) at(x, cy) = x + k < w ? at(x + k, cy) : Cell{U' ', fg, bg};
        break;
      }
      case '@': {
        const int k = arg(0, 1);
        for (int x = w - 1; x >= cx; --x) at(x, cy) = x - k >= cx ? at(x - k, cy) : Cell{U' ', fg, bg};
        break;
      }
      case 'S':
        for (int i = 0; i < arg(0, 1); ++i) scrollUp();
        break;
      case 'm': sgr(); break;
      case 'h':
      case 'l':
        if (priv && arg(0, 0) == 25) cursorVisible = final == 'h';
        if (priv && arg(0, 0) == 1049) erase(0, 0, w, h - 1);
        break;
      case 's':
        savedX = cx;
        savedY = cy;
        break;
      case 'u':
        cx = savedX;
        cy = savedY;
        break;
      default: break;  // modes, cursor shape, reports: not needed for a picture
    }
  }

  void feed(const std::string& bytes) {
    for (char ch : bytes) {
      const unsigned char b = static_cast<unsigned char>(ch);
      if (utf8Need > 0) {
        utf8.push_back(ch);
        if (--utf8Need == 0) {
          const std::u32string d = utf::fromUtf8(utf8);
          utf8.clear();
          if (st == St::Ground && !d.empty()) put(d[0]);
        }
        continue;
      }
      switch (st) {
        case St::Ground:
          if (b == 0x1B) {
            st = St::Esc;
          } else if (b == '\r') {
            cx = 0;
            wrapPending = false;
          } else if (b == '\n') {
            lineFeed();
            wrapPending = false;
          } else if (b == '\b') {
            cx = std::max(0, cx - 1);
            wrapPending = false;
          } else if (b == '\t') {
            cx = std::min(w - 1, (cx / 8 + 1) * 8);
          } else if (b >= 0x20 && b < 0x7F) {
            put(b);
          } else if (b >= 0xC0) {
            utf8.assign(1, ch);
            utf8Need = b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : 1;
          }
          break;
        case St::Esc:
          if (b == '[') {
            st = St::Csi;
            params.clear();
          } else if (b == ']') {
            st = St::Osc;
          } else if (b == '(' || b == ')' || b == '#') {
            st = St::EscSkip;
          } else if (b == '7') {
            savedX = cx;
            savedY = cy;
            st = St::Ground;
          } else if (b == '8') {
            cx = savedX;
            cy = savedY;
            st = St::Ground;
          } else {
            st = St::Ground;
          }
          break;
        case St::EscSkip:
          st = St::Ground;
          break;
        case St::Csi:
          if (b >= 0x40 && b <= 0x7E) {
            csi(static_cast<char>(b));
            st = St::Ground;
          } else {
            params.push_back(ch);
          }
          break;
        case St::Osc:
          if (b == 0x07) st = St::Ground;
          else if (b == 0x1B) st = St::OscEsc;
          break;
        case St::OscEsc:
          st = b == '\\' ? St::Ground : St::Osc;
          break;
      }
    }
  }

  std::u32string row(int y) const {
    std::u32string s;
    for (int x = 0; x < w; ++x) s.push_back(at(x, y).ch);
    while (!s.empty() && s.back() == U' ') s.pop_back();
    return s;
  }

  std::string text() const {
    std::string out;
    for (int y = 0; y < h; ++y) out += utf::toUtf8(row(y)) + "\n";
    return out;
  }

  bool contains(std::string_view needle) const {
    const std::u32string n = utf::fromUtf8(needle);
    for (int y = 0; y < h; ++y) {
      if (row(y).find(n) != std::u32string::npos) return true;
    }
    return false;
  }

  std::string html() const {
    char buf[64];
    std::string out = "<pre class=\"term\">";
    for (int y = 0; y < h; ++y) {
      std::uint32_t pf = 0xFFFFFFFF, pb = 0xFFFFFFFF;
      bool open = false;
      for (int x = 0; x < w; ++x) {
        const Cell& c = at(x, y);
        if (c.fg != pf || c.bg != pb) {
          if (open) out += "</span>";
          std::snprintf(buf, sizeof buf, "<span style=\"color:#%06X;background:#%06X\">", c.fg, c.bg);
          out += buf;
          open = true;
          pf = c.fg;
          pb = c.bg;
        }
        const char32_t ch = c.ch;
        if (ch == U'<') out += "&lt;";
        else if (ch == U'>') out += "&gt;";
        else if (ch == U'&') out += "&amp;";
        else out += utf::toUtf8(std::u32string(1, ch));
      }
      if (open) out += "</span>";
      out += "\n";
    }
    out += "</pre>";
    return out;
  }
};

// ---------------------------------------------------------------------------
// The pseudo console and the program inside it.

struct Pty {
  HPCON hpc = nullptr;
  HANDLE inW = nullptr, outR = nullptr;
  PROCESS_INFORMATION pi{};
  std::vector<char> attrs;
  std::thread reader;
  std::mutex mu;
  std::string pending;
  Term term;

  Pty(int w, int h) : term(w, h) {}
  ~Pty() { close(); }

  bool start(const std::wstring& cmdline, const fs::path& cwd) {
    HANDLE inR = nullptr, outW = nullptr;
    if (!CreatePipe(&inR, &inW, nullptr, 0) || !CreatePipe(&outR, &outW, nullptr, 0)) return false;
    if (FAILED(CreatePseudoConsole({static_cast<SHORT>(term.w), static_cast<SHORT>(term.h)}, inR, outW, 0, &hpc))) {
      return false;
    }
    CloseHandle(inR);
    CloseHandle(outW);

    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof si;
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;  // don't hand the child our own pipes
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    attrs.resize(size);
    si.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrs.data());
    InitializeProcThreadAttributeList(si.lpAttributeList, 1, 0, &size);
    UpdateProcThreadAttribute(si.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_PSEUDOCONSOLE, hpc, sizeof hpc, nullptr,
                              nullptr);
    std::wstring cl = cmdline;
    if (!CreateProcessW(nullptr, cl.data(), nullptr, nullptr, FALSE, EXTENDED_STARTUPINFO_PRESENT, nullptr,
                        cwd.c_str(), &si.StartupInfo, &pi)) {
      return false;
    }
    reader = std::thread([this] {
      char buf[8192];
      DWORD n = 0;
      while (ReadFile(outR, buf, sizeof buf, &n, nullptr) && n > 0) {
        std::lock_guard<std::mutex> lock(mu);
        pending.append(buf, n);
      }
    });
    return true;
  }

  void send(const std::string& s) {
    DWORD n = 0;
    WriteFile(inW, s.data(), static_cast<DWORD>(s.size()), &n, nullptr);
  }

  void settle(int ms = 250) {
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
    std::string got;
    {
      std::lock_guard<std::mutex> lock(mu);
      got.swap(pending);
    }
    raw += got;
    term.feed(got);
  }

  std::string raw;  // everything ConPTY sent, for debugging a snapshot

  void resize(int w, int h) {
    ResizePseudoConsole(hpc, {static_cast<SHORT>(w), static_cast<SHORT>(h)});
    term = Term(w, h);
  }

  bool waitExit(DWORD ms, DWORD& code) {
    if (WaitForSingleObject(pi.hProcess, ms) != WAIT_OBJECT_0) return false;
    GetExitCodeProcess(pi.hProcess, &code);
    return true;
  }

  void close() {
    if (pi.hProcess && WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 99);
    if (hpc) ClosePseudoConsole(hpc);
    hpc = nullptr;
    if (inW) CloseHandle(inW);
    inW = nullptr;
    if (reader.joinable()) reader.join();
    if (outR) CloseHandle(outR);
    outR = nullptr;
    if (pi.hProcess) CloseHandle(pi.hProcess);
    if (pi.hThread) CloseHandle(pi.hThread);
    pi = {};
    if (!attrs.empty()) DeleteProcThreadAttributeList(reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(attrs.data()));
    attrs.clear();
  }
};

// Keys in "win32-input-mode" (CSI Vk;Sc;Uc;Kd;Cs;Rc _), which ConPTY turns
// back into exact key events: the program sees what a real keyboard sends.
std::string keyEvent(WORD vk, wchar_t ch, DWORD state, bool down) {
  char buf[96];
  std::snprintf(buf, sizeof buf, "\x1b[%u;%u;%u;%u;%lu;1_", vk, MapVirtualKeyW(vk, MAPVK_VK_TO_VSC),
                static_cast<unsigned>(ch), down ? 1u : 0u, state);
  return buf;
}

std::string press(WORD vk, wchar_t ch = 0, DWORD state = 0) {
  return keyEvent(vk, ch, state, true) + keyEvent(vk, ch, state, false);
}

constexpr DWORD kCtrl = LEFT_CTRL_PRESSED, kShift = SHIFT_PRESSED, kAlt = LEFT_ALT_PRESSED;

std::string ctrl(char letter) { return press(static_cast<WORD>(letter), static_cast<wchar_t>(letter - '@'), kCtrl); }
std::string ctrlShift(char letter) {
  return press(static_cast<WORD>(letter), static_cast<wchar_t>(letter - '@'), kCtrl | kShift);
}
std::string alt(char letter) { return press(static_cast<WORD>(letter), static_cast<wchar_t>(letter + 32), kAlt); }
std::string key(WORD vk, DWORD state = 0) {
  wchar_t ch = 0;
  if (vk == VK_RETURN) ch = L'\r';
  if (vk == VK_ESCAPE) ch = 0x1B;
  if (vk == VK_TAB) ch = L'\t';
  if (vk == VK_BACK) ch = 0x08;
  return press(vk, ch, state);
}

// ---------------------------------------------------------------------------

struct Runner {
  fs::path exe, out, work;
  int checks = 0, failures = 0;
  std::string page;  // HTML of every snapshot

  void check(bool ok, const char* what) {
    ++checks;
    if (!ok) {
      ++failures;
      std::printf("  FAIL: %s\n", what);
    }
  }

  void snap(Pty& p, const std::string& name) {
    std::ofstream(out / (name + ".txt"), std::ios::binary) << p.term.text();
    page += "<h2>" + name + "</h2>\n" + p.term.html() + "\n";
    std::string esc;
    for (char c : p.raw) {
      if (c == '\x1b') esc += "\\e";
      else if (c == '\r') esc += "\\r";
      else if (c == '\n') esc += "\\n\n";
      else esc.push_back(c);
    }
    std::ofstream(out / (name + ".raw.txt"), std::ios::binary) << esc;
  }

  // Types like a person: one key at a time, so it isn't taken for a paste.
  void type(Pty& p, std::string_view text) {
    for (char32_t c : utf::fromUtf8(text)) {
      p.send(utf::toUtf8(std::u32string(1, c)));
      std::this_thread::sleep_for(std::chrono::milliseconds(30));
    }
  }

  void keys(Pty& p, const std::string& k, int settleMs = 120) {
    p.send(k);
    p.settle(settleMs);
  }

  std::string readFile(const fs::path& f) {
    std::ifstream in(f, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  }

  void writeFile(const fs::path& f, const std::string& bytes) { std::ofstream(f, std::ios::binary) << bytes; }

  bool launch(Pty& p, const std::wstring& args) {
    const std::wstring cl = L"\"" + exe.wstring() + L"\" " + args;
    if (!p.start(cl, work)) {
      std::printf("  FAIL: couldn't start %ls\n", cl.c_str());
      ++failures;
      return false;
    }
    p.settle(700);
    return true;
  }

  void exitCleanly(Pty& p) {
    p.send(alt('X'));
    DWORD code = 1234;
    const bool exited = p.waitExit(3000, code);
    check(exited, "Alt+X exits");
    check(exited && code == 0, "exit code is 0");
  }
};

// Leaves other programs' clipboard contents alone: runs the clipboard test
// only when the clipboard holds plain text (or nothing), and puts it back.
struct ClipboardGuard {
  bool usable = false;
  bool hadText = false;
  std::wstring saved;
  HWND owner = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);

  ClipboardGuard() {
    if (!OpenClipboard(owner)) return;
    usable = true;
    for (UINT f = EnumClipboardFormats(0); f; f = EnumClipboardFormats(f)) {
      if (f != CF_UNICODETEXT && f != CF_TEXT && f != CF_OEMTEXT && f != CF_LOCALE) usable = false;
    }
    if (usable) {
      if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (auto* p = static_cast<const wchar_t*>(GlobalLock(h))) {
          saved = p;
          hadText = true;
          GlobalUnlock(h);
        }
      }
    }
    CloseClipboard();
  }

  ~ClipboardGuard() {
    if (!usable || !OpenClipboard(owner)) return;
    EmptyClipboard();
    if (hadText) {
      const SIZE_T bytes = (saved.size() + 1) * sizeof(wchar_t);
      if (HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
        memcpy(GlobalLock(h), saved.c_str(), bytes);
        GlobalUnlock(h);
        if (!SetClipboardData(CF_UNICODETEXT, h)) GlobalFree(h);
      }
    }
    CloseClipboard();
  }
};

int wmain(int argc, wchar_t** argv) {
  if (argc < 3) {
    std::printf("usage: ptydrive <edit.exe> <outdir>\n");
    return 2;
  }
  Runner r;
  r.exe = fs::absolute(argv[1]);
  r.out = fs::absolute(argv[2]);
  r.work = r.out / L"work";
  std::error_code ec;
  fs::remove_all(r.work, ec);
  fs::create_directories(r.work);

  // 1. A new file: typing, auto-indent, save, the frame and status line.
  std::printf("new file, typing, auto-indent, save\n");
  {
    Pty p(100, 30);
    if (r.launch(p, L"new.txt")) {
      r.snap(p, "01-new-file");
      r.check(p.term.contains("new.txt"), "window title shows new.txt");
      r.check(p.term.contains("New file"), "status says it's a new file");
      r.type(p, "Hello, world");
      p.settle();
      r.check(p.term.contains("F1 Help"), "key hints replace the message once you type");
      r.keys(p, key(VK_RETURN));
      r.type(p, "    indented");
      r.keys(p, key(VK_RETURN));
      r.type(p, "x");
      p.settle();
      r.check(p.term.contains("3:6"), "frame shows line 3, column 6 after auto-indent");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(r.work / L"new.txt") == "Hello, world\r\n    indented\r\n    x", "saved bytes are right (CRLF)");
      r.check(p.term.contains("Saved new.txt"), "status confirms the save");
      r.keys(p, key(VK_UP, kShift) + key(VK_LEFT, kShift) + key(VK_LEFT, kShift));
      r.snap(p, "02-typed-with-selection");
      r.exitCleanly(p);
    }
  }

  // 2. Clipboard, Windows Terminal-style paste bursts, undo and redo.
  std::printf("clipboard, paste burst, undo/redo\n");
  {
    ClipboardGuard guard;
    if (!guard.usable) {
      std::printf("  (skipped: the clipboard holds more than plain text, and this test would replace it)\n");
    } else {
      Pty p(100, 30);
      if (r.launch(p, L"clip.txt")) {
        const fs::path f = r.work / L"clip.txt";
        r.type(p, "alpha beta");
        r.keys(p, key(VK_HOME, kShift) + ctrl('C') + key(VK_END) + key(VK_RETURN) + ctrl('V'));
        r.keys(p, key(VK_RETURN));
        p.send("one\rtwo");  // arrives in one read, as a terminal paste does
        p.settle(300);
        r.keys(p, ctrl('S'), 300);
        r.check(r.readFile(f) == "alpha beta\r\nalpha beta\r\none\r\ntwo", "copy, paste and the paste burst all landed");
        r.keys(p, ctrl('Z') + ctrl('S'), 300);
        r.check(r.readFile(f) == "alpha beta\r\nalpha beta\r\n", "one undo removes the whole paste burst");
        r.keys(p, ctrl('Z') + ctrl('Z') + ctrl('Z') + ctrl('Z') + ctrl('S'), 300);
        r.check(r.readFile(f) == "alpha ", "typing undoes a word at a time");
        r.keys(p, ctrl('Y') + ctrl('S'), 300);
        r.check(r.readFile(f) == "alpha beta", "redo brings the word back");
        r.exitCleanly(p);
      }
    }
  }

  // 3. A Windows-1252 file with LF endings comes back out exactly that way.
  std::printf("encoding and line endings preserved\n");
  {
    const fs::path f = r.work / L"ansi.txt";
    r.writeFile(f, "caf\xE9\nline two\n");
    Pty p(100, 30);
    if (r.launch(p, L"ansi.txt")) {
      r.check(p.term.contains("Windows-1252"), "status shows Windows-1252");
      r.check(p.term.contains("LF"), "status shows LF");
      r.check(p.term.contains("café"), "é decoded from 1252");
      r.keys(p, key(VK_END, kCtrl));
      r.type(p, "end");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "caf\xE9\nline two\nend", "saved as 1252 with LF");
      r.exitCleanly(p);
    }
  }

  // 4. Borland blocks, moving and duplicating lines.
  std::printf("Borland block copy, move line, duplicate\n");
  {
    const fs::path f = r.work / L"block.txt";
    r.writeFile(f, "one\r\ntwo\r\nthree\r\n");
    Pty p(100, 30);
    if (r.launch(p, L"block.txt")) {
      r.keys(p, ctrl('K') + press('B', 'b'));
      r.keys(p, key(VK_DOWN));
      r.keys(p, ctrl('K') + press('K', 'k'));
      r.snap(p, "03-borland-block");
      r.keys(p, key(VK_END, kCtrl));
      r.keys(p, ctrl('K') + press('C', 'c'));
      r.keys(p, key(VK_UP, kAlt));
      r.keys(p, ctrl('D'));
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "one\r\ntwo\r\none\r\none\r\nthree\r\n", "block copied, line moved up, line duplicated");
      r.exitCleanly(p);
    }
  }

  // 5. Dark theme, help, and the "save changes?" prompt on exit.
  std::printf("dark theme, help, save prompt on exit\n");
  {
    Pty p(100, 30);
    if (r.launch(p, L"--theme=dark dark.txt")) {
      r.type(p, "x");
      r.keys(p, key(VK_F1), 250);
      r.snap(p, "04-help-dark");
      r.check(p.term.contains("Save as"), "help shows the key list");
      r.check(!p.term.contains("Borland blocks"), "the end of the help is below the first page");
      r.keys(p, key(VK_END), 200);
      r.check(p.term.contains("Borland blocks"), "End scrolls the help to its end");
      r.keys(p, key(VK_ESCAPE), 250);
      r.keys(p, alt('X'), 250);
      r.snap(p, "05-save-prompt-dark");
      r.check(p.term.contains("has been modified"), "exit asks to save");
      p.send(press('N', 'n'));
      DWORD code = 1234;
      r.check(p.waitExit(3000, code) && code == 0, "N quits without saving");
      r.check(!fs::exists(r.work / L"dark.txt"), "nothing was written");
    }
  }

  // 6. An untitled document: F2 opens Save As.
  std::printf("untitled document, Save As dialog\n");
  {
    Pty p(100, 30);
    if (r.launch(p, L"")) {
      r.check(p.term.contains("NONAME00.TXT"), "untitled window is NONAME00.TXT");
      r.type(p, "abc");
      r.keys(p, key(VK_F2), 250);
      r.snap(p, "06-save-as-classic");
      r.check(p.term.contains("Save File As"), "F2 on an untitled file asks for a name");
      r.type(p, "saved-as.txt");
      r.keys(p, key(VK_RETURN), 300);
      r.check(r.readFile(r.work / L"saved-as.txt") == "abc", "Save As wrote the file");
      r.check(p.term.contains("saved-as.txt"), "window title follows the new name");
      r.exitCleanly(p);
    }
  }

  // 7. The mouse (click, double-click a word, wheel) and resizing the window.
  // Mouse input goes in as the SGR sequences a terminal sends (1-based x;y).
  std::printf("mouse and resize\n");
  {
    const fs::path f = r.work / L"mouse.txt";
    std::string many = "first line\r\nsecond line\r\nthird\r\n";
    for (int i = 4; i <= 60; ++i) many += "line " + std::to_string(i) + "\r\n";
    r.writeFile(f, many);
    auto click = [](int x, int y) {
      const std::string at = std::to_string(x + 1) + ";" + std::to_string(y + 1);
      return "\x1b[<0;" + at + "M\x1b[<0;" + at + "m";
    };
    Pty p(100, 30);
    if (r.launch(p, L"mouse.txt")) {
      // Text starts at screen column 1, row 2 (menu bar, then the frame).
      r.keys(p, click(3, 3) + click(3, 3), 200);  // double-click "second"
      r.type(p, "2nd");
      r.keys(p, click(40, 4), 150);  // past the end of "third"
      r.type(p, "!");
      p.settle();
      r.check(p.term.contains("2nd line") && p.term.contains("third!"), "double-click selected a word; click placed the cursor");
      r.keys(p, "\x1b[<65;20;10M\x1b[<65;20;10M", 200);  // wheel down twice: 6 lines
      r.check(!p.term.contains("first line") && p.term.contains("line 7"), "the wheel scrolls the view");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f).rfind("first line\r\n2nd line\r\nthird!\r\nline 4\r\n", 0) == 0, "mouse edits saved");

      p.resize(70, 20);
      p.settle(500);
      r.snap(p, "07-resized-70x20");
      r.check(p.term.row(1).size() == 70 && p.term.row(1).back() == U'╗', "frame redrawn at the new width");
      r.check(p.term.contains("INS"), "status line redrawn at the new size");
      r.exitCleanly(p);
    }
  }

  std::ofstream html(r.out / L"snapshots.html", std::ios::binary);
  html << "<!doctype html><meta charset=\"utf-8\"><title>Edit snapshots</title>"
          "<style>body{background:#222;color:#ddd;font-family:sans-serif}"
          ".term{font-family:Consolas,'Cascadia Mono',monospace;font-size:14px;line-height:1.15;display:inline-block}"
          "</style>\n"
       << r.page;

  std::printf("%d checks, %d failed\n", r.checks, r.failures);
  return r.failures == 0 ? 0 : 1;
}
