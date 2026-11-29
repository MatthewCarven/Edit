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

  // A wide character (CJK, emoji) fills two cells: itself, then ch == 0.
  void put(char32_t c) {
    if (wrapPending) {
      cx = 0;
      lineFeed();
      wrapPending = false;
    }
    const int cw = utf::charWidth(c);
    if (cw == 2 && cx + 1 >= w) {
      at(cx, cy) = Cell{U' ', fg, bg};  // no room on this row: it goes to the next
      cx = 0;
      lineFeed();
    }
    Cell& cell = at(cx, cy);
    cell.ch = c;
    cell.fg = fg;
    cell.bg = bg;
    if (cw == 2) at(cx + 1, cy) = Cell{0, fg, bg};
    if (cx + cw >= w) {
      cx = w - 1;
      wrapPending = true;
    } else {
      cx += cw;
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
    for (int x = 0; x < w; ++x) {
      if (at(x, y).ch != 0) s.push_back(at(x, y).ch);  // a wide char's right half adds nothing
    }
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
        if (ch == 0) continue;  // the right half of a wide character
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

  // What a terminal does when its tab is closed: the program gets a
  // CTRL_CLOSE_EVENT. ClosePseudoConsole can wait for the program, so it runs
  // on a thread of its own.
  std::thread closer;
  void closeConsole() {
    HPCON h = hpc;
    hpc = nullptr;
    if (h) closer = std::thread([h] { ClosePseudoConsole(h); });
  }

  void close() {
    if (pi.hProcess && WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT) TerminateProcess(pi.hProcess, 99);
    if (hpc) ClosePseudoConsole(hpc);
    hpc = nullptr;
    if (closer.joinable()) closer.join();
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

  // Each run starts from no edit.ini (the tests point EDIT_INI at work\edit.ini,
  // never at the real one) unless keepConfig carries the last run's settings on.
  // privateClipboard: EDIT_CLIPBOARD=private, so Edit never touches the
  // Windows clipboard and the test runs whatever the clipboard holds.
  bool launch(Pty& p, const std::wstring& args, bool keepConfig = false, bool privateClipboard = false) {
    std::error_code ec;
    if (!keepConfig) fs::remove(work / L"edit.ini", ec);
    const std::wstring cl = L"\"" + exe.wstring() + L"\" " + args;
    SetEnvironmentVariableW(L"EDIT_CLIPBOARD", privateClipboard ? L"private" : nullptr);
    const bool started = p.start(cl, work);
    SetEnvironmentVariableW(L"EDIT_CLIPBOARD", nullptr);
    if (!started) {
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
  // Edit keeps settings in edit.ini; the tests must never touch the real one.
  SetEnvironmentVariableW(L"EDIT_INI", (r.work / L"edit.ini").c_str());
  fs::path realIni;
  {
    wchar_t buf[MAX_PATH];
    const DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) realIni = fs::path(std::wstring(buf, n)) / L"Edit" / L"edit.ini";
  }
  const bool realExisted = !realIni.empty() && fs::exists(realIni, ec);
  const fs::file_time_type realTime = realExisted ? fs::last_write_time(realIni, ec) : fs::file_time_type{};
  const fs::path portableIni = r.exe.parent_path() / L"edit.ini";
  const bool portableExisted = fs::exists(portableIni, ec);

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
      r.check(!p.term.contains("closes this window"), "the end of the help is below the first page");
      r.keys(p, key(VK_END), 200);
      r.check(p.term.contains("closes this window"), "End scrolls the help to its end");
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

  // --- M2: the desktop ---

  // 8. Several windows: F6, Alt+number, Tile, Save all, closing with a prompt.
  std::printf("windows: F6, Alt+2, tile, save all, close\n");
  {
    r.writeFile(r.work / L"a.txt", "alpha\r\n");
    r.writeFile(r.work / L"b.txt", "bravo\r\n");
    Pty p(100, 30);
    if (r.launch(p, L"a.txt b.txt")) {
      r.check(p.term.contains("a.txt") && p.term.contains("b.txt"), "both files open, each in a window");
      r.check(p.term.at(100 - 7, 2).ch == U'2', "the front window is number 2");
      r.type(p, "X");                          // b, the front window
      r.keys(p, key(VK_F6), 150);              // to a
      r.type(p, "Y");
      r.keys(p, press('2', '2', kAlt), 150);   // Alt+2: back to b
      r.type(p, "Z");
      r.keys(p, alt('W'), 200);
      r.check(p.term.contains("Cascade") && p.term.contains("Alt+0"), "Alt+W opens the Window menu");
      r.keys(p, press('T', 't'), 250);
      const std::u32string top = p.term.row(1);
      r.check(std::count(top.begin(), top.end(), U'╔') + std::count(top.begin(), top.end(), U'┌') == 2,
              "Tile puts the two windows side by side");
      r.snap(p, "08-tiled");
      r.keys(p, alt('F'), 200);
      r.keys(p, press('L', 'l'), 300);  // Save all
      r.check(r.readFile(r.work / L"a.txt") == "Yalpha\r\n", "Save all saved a.txt");
      r.check(r.readFile(r.work / L"b.txt") == "XZbravo\r\n", "Save all saved b.txt");
      r.keys(p, key(VK_F6), 150);
      r.type(p, "!");
      r.keys(p, press(VK_F3, 0, kAlt), 250);
      r.check(p.term.contains("has been modified"), "Alt+F3 on a modified window asks first");
      r.keys(p, key(VK_ESCAPE), 200);
      r.check(p.term.contains("a.txt") && p.term.contains("b.txt"), "Cancel keeps the window");
      r.keys(p, press(VK_F3, 0, kAlt), 250);
      r.keys(p, press('N', 'n'), 250);
      r.check(!p.term.contains("a.txt") && p.term.contains("b.txt"), "No closes it without saving");
      r.check(r.readFile(r.work / L"a.txt") == "Yalpha\r\n", "the closed file wasn't written");
      r.exitCleanly(p);
    }
  }

  // 9. Menus by keyboard and mouse, New from the menu, the window list.
  std::printf("menus: F10, Alt+letter, mouse; window list\n");
  {
    auto click = [](int x, int y) {
      const std::string at = std::to_string(x + 1) + ";" + std::to_string(y + 1);
      return "\x1b[<0;" + at + "M\x1b[<0;" + at + "m";
    };
    Pty p(100, 30);
    if (r.launch(p, L"")) {
      r.keys(p, key(VK_F10), 200);
      r.check(!p.term.contains("Save all"), "F10 highlights the bar without opening a menu");
      r.keys(p, key(VK_RETURN), 200);
      r.check(p.term.contains("Save all") && p.term.contains("Ctrl+N"), "Enter opens the File menu");
      r.check(p.term.contains("Start a new file"), "the status line describes the highlighted item");
      r.snap(p, "09-file-menu");
      r.keys(p, key(VK_ESCAPE), 150);
      r.check(!p.term.contains("Save all"), "Esc closes the drop-down");
      r.keys(p, key(VK_ESCAPE), 150);
      r.keys(p, alt('E'), 200);
      r.check(p.term.contains("Undo") && p.term.contains("Select all"), "Alt+E opens the Edit menu");
      r.keys(p, key(VK_RIGHT), 200);
      r.check(p.term.contains("Go to line number"), "Right moves to the Search menu");
      r.keys(p, key(VK_ESCAPE) + key(VK_ESCAPE), 200);
      // Titles: " File " at 1, " Edit " at 7, " Search " at 13, " Window " at 21, " Options " at 29, " Help " at 38.
      r.keys(p, click(24, 0), 200);
      r.check(p.term.contains("Cascade"), "clicking Window opens it");
      r.keys(p, click(40, 0), 200);
      r.check(p.term.contains("About") && !p.term.contains("Cascade"), "clicking Help switches menus");
      r.keys(p, click(60, 15), 200);
      r.check(!p.term.contains("About"), "a click elsewhere closes the menu");
      r.keys(p, click(3, 0), 200);
      r.keys(p, click(4, 2), 300);  // File > New
      r.check(p.term.contains("NONAME01.TXT"), "File > New by mouse opens NONAME01.TXT");
      r.keys(p, press('0', '0', kAlt), 250);
      r.check(p.term.contains("Window List") && p.term.contains("NONAME00.TXT"), "Alt+0 lists the windows");
      r.snap(p, "09-window-list");
      r.keys(p, key(VK_DOWN), 100);
      r.keys(p, key(VK_RETURN), 250);
      r.check(p.term.contains("NONAME00.TXT") && !p.term.contains("NONAME01.TXT"),
              "choosing NONAME00 brings it to the front, over NONAME01");
      r.exitCleanly(p);
    }
  }

  // 10. The file dialog: patterns, folders, opening from the list.
  std::printf("file dialog: filter, folders, open\n");
  {
    fs::create_directories(r.work / L"sub");
    r.writeFile(r.work / L"sub" / L"inner.txt", "inside\r\n");
    r.writeFile(r.work / L"notes.md", "# notes\r\n");
    Pty p(100, 30);
    if (r.launch(p, L"")) {
      r.keys(p, ctrl('O'), 300);
      r.check(p.term.contains("Open a File"), "Ctrl+O opens the file dialog");
      r.check(p.term.contains("sub\\") && p.term.contains("notes.md") && p.term.contains("a.txt"),
              "the list shows folders and files");
      r.type(p, "*.md");
      r.keys(p, key(VK_RETURN), 250);
      r.check(p.term.contains("notes.md") && !p.term.contains("a.txt"), "a pattern filters the list");
      r.type(p, "*.*");
      r.keys(p, key(VK_RETURN), 250);
      r.keys(p, alt('F'), 150);         // jump to the Files list
      r.keys(p, key(VK_DOWN), 150);     // ..\ -> sub\ (folders come first)
      r.keys(p, key(VK_RETURN), 250);   // into sub
      r.check(p.term.contains("inner.txt") && !p.term.contains("notes.md"), "Enter on a folder goes into it");
      r.keys(p, key(VK_DOWN), 150);
      r.snap(p, "10-file-dialog");
      r.check(p.term.contains("8 bytes"), "the info line shows the file's size");
      r.keys(p, key(VK_RETURN), 300);
      r.check(p.term.contains("inside") && !p.term.contains("NONAME00"),
              "the file opens in place of the untouched NONAME00 window");
      r.keys(p, ctrl('O'), 300);
      r.type(p, "..\\a.txt");
      r.keys(p, key(VK_RETURN), 300);
      r.check(p.term.contains("Yalpha"), "a relative path from the file's own folder opens");
      r.check(p.term.contains("inner.txt"), "and the first window is still open behind it");
      r.exitCleanly(p);
    }
  }

  // 11. Options: the Colors and Editor dialogs; exit with two modified files.
  std::printf("options: colors, tab size; exit prompts\n");
  {
    Pty p(100, 30);
    if (r.launch(p, L"tabs.txt")) {
      r.check(p.term.at(10, 5).bg == 0x0000AA, "starts in Borland blue");
      r.keys(p, alt('O'), 200);
      r.keys(p, press('C', 'c'), 250);
      r.check(p.term.contains("Classic Borland blue"), "Options > Colors opens");
      r.snap(p, "11-colors-dialog");
      r.keys(p, key(VK_DOWN), 100);
      r.keys(p, key(VK_RETURN), 250);
      r.check(p.term.at(10, 5).bg == 0x1E1E1E, "choosing Dark recolours the window");
      r.snap(p, "11-dark-from-options");
      r.keys(p, alt('O'), 200);
      r.keys(p, press('E', 'e'), 250);
      r.check(p.term.contains("Tab size"), "Options > Editor opens");
      r.snap(p, "11-editor-options");
      r.type(p, "8");
      r.keys(p, key(VK_RETURN), 250);
      r.keys(p, key(VK_TAB), 100);
      r.type(p, "x");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(r.work / L"tabs.txt") == "        x", "Tab now indents to column 8");
      r.keys(p, ctrl('N'), 200);
      r.type(p, "q");
      r.keys(p, key(VK_F6), 150);
      r.type(p, "y");
      r.keys(p, alt('X'), 250);
      r.check(p.term.contains("tabs.txt has been modified"), "exit asks about the front window first");
      r.keys(p, key(VK_ESCAPE), 250);
      DWORD code = 0;
      r.check(!p.waitExit(300, code), "Cancel stays in Edit");
      r.keys(p, alt('X'), 250);
      r.keys(p, press('N', 'n'), 250);
      r.check(p.term.contains("NONAME00.TXT has been modified"), "then about the next modified window");
      p.send(press('N', 'n'));
      r.check(p.waitExit(3000, code) && code == 0, "No to both quits");
      r.check(r.readFile(r.work / L"tabs.txt") == "        x", "nothing more was written");
    }
  }

  // 12. Windows by mouse and keyboard: resize, move, zoom, Ctrl+F5, close box.
  std::printf("windows by mouse: resize, move, zoom, size/move keys, close box\n");
  {
    auto mouse = [](int code, int x, int y, bool down) {
      return "\x1b[<" + std::to_string(code) + ";" + std::to_string(x + 1) + ";" + std::to_string(y + 1) +
             (down ? "M" : "m");
    };
    auto drag = [&](int x0, int y0, int x1, int y1) {
      return mouse(0, x0, y0, true) + mouse(32, (x0 + x1) / 2, (y0 + y1) / 2, true) + mouse(32, x1, y1, true) +
             mouse(0, x1, y1, false);
    };
    auto click = [&](int x, int y) { return mouse(0, x, y, true) + mouse(0, x, y, false); };
    Pty p(100, 30);
    if (r.launch(p, L"")) {
      r.keys(p, ctrl('N'), 200);  // NONAME01 at (1,2), 99 x 27
      r.check(p.term.at(1, 2).ch == U'╔' && p.term.at(99, 28).ch == U'╝', "a second window steps in by one");
      r.keys(p, drag(99, 28, 60, 20), 300);  // the bottom-right corner
      r.check(p.term.at(60, 2).ch == U'╗' && p.term.at(60, 20).ch == U'╝', "dragging the corner resizes");
      r.keys(p, drag(30, 2, 40, 6), 300);    // the title bar
      r.check(p.term.at(11, 6).ch == U'╔' && p.term.at(70, 6).ch == U'╗', "dragging the title moves");
      r.snap(p, "12-moved");
      r.keys(p, click(30, 6) + click(30, 6), 300);  // double-click the title
      r.check(p.term.at(0, 1).ch == U'╔' && p.term.at(99, 1).ch == U'╗' && p.term.contains("[↕]"),
              "double-clicking the title zooms");
      r.keys(p, click(96, 1), 300);  // the [↕] box
      r.check(p.term.at(11, 6).ch == U'╔' && p.term.contains("[↑]"), "the zoom box puts it back");
      r.keys(p, press(VK_F5, 0, kCtrl), 150);
      r.keys(p, key(VK_LEFT) + key(VK_LEFT) + key(VK_LEFT), 150);
      for (int i = 0; i < 5; ++i) p.send(key(VK_LEFT, kShift));
      p.settle(150);
      r.check(p.term.contains("Resize"), "Ctrl+F5 shows the size/move keys");
      r.keys(p, key(VK_RETURN), 200);
      r.check(p.term.at(8, 6).ch == U'╔' && p.term.at(62, 6).ch == U'╗', "arrows move, Shift+arrows resize");
      r.keys(p, click(10, 6), 300);  // the [■] close box
      r.check(!p.term.contains("NONAME01"), "the close box closes the window");
      r.keys(p, ctrl('W'), 250);
      r.check(!p.term.contains("NONAME00") && p.term.at(50, 10).ch == U'░', "Ctrl+W closes the last one: bare desktop");
      r.check(p.term.contains("Ctrl+N New") && !p.term.contains("INS"), "the status line changes with no window open");
      r.snap(p, "12-empty-desktop");
      r.keys(p, ctrl('N'), 250);
      r.check(p.term.contains("NONAME00.TXT"), "Ctrl+N opens a window again");
      r.exitCleanly(p);
    }
  }

  // --- M3: power editing ---

  // 13. Find, Search again, Replace with prompts, regex Change all, one undo.
  std::printf("find, search again, replace, regex change all\n");
  {
    const fs::path f = r.work / L"find.txt";
    r.writeFile(f, "one two one\r\nTwo one\r\nthree");
    Pty p(100, 30);
    if (r.launch(p, L"find.txt")) {
      r.keys(p, ctrl('F'), 250);
      r.check(p.term.contains("Find Text") && p.term.contains("Regular expression"), "Ctrl+F opens Find");
      r.snap(p, "13-find-dialog");
      r.type(p, "one");
      r.keys(p, key(VK_RETURN), 250);
      r.type(p, "1");  // typing replaces the found (selected) text
      r.keys(p, ctrl('L'), 200);
      r.type(p, "1");
      r.keys(p, ctrl('L'), 200);
      r.type(p, "1");
      r.keys(p, ctrl('L'), 250);
      r.check(p.term.contains("\"one\" not found"), "Search again says when there are no more");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "1 two 1\r\nTwo 1\r\nthree", "Find and Ctrl+L found each one in turn");

      r.keys(p, ctrl('H'), 250);
      r.check(p.term.contains("Replace Text") && p.term.contains("Change all"), "Ctrl+H opens Replace");
      r.type(p, "two");
      r.keys(p, key(VK_TAB), 100);
      r.type(p, "2");
      r.keys(p, alt('E'), 100);  // origin: entire scope
      r.keys(p, key(VK_RETURN), 300);
      r.check(p.term.contains("Replace this occurrence?"), "Replace asks about each match");
      r.snap(p, "13-replace-prompt");
      r.keys(p, press('Y', 'y'), 300);
      r.check(p.term.contains("Replace this occurrence?"), "and then the next one");
      r.keys(p, press('N', 'n'), 300);
      r.check(p.term.contains("Replaced 1 occurrence"), "No skips it; the count is reported");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "1 2 1\r\nTwo 1\r\nthree", "Yes replaced the first, No left \"Two\"");

      r.keys(p, ctrl('H'), 250);
      r.type(p, "(\\w+) 1");
      r.keys(p, key(VK_TAB), 100);
      r.type(p, "$1-one");
      r.keys(p, alt('R'), 100);  // regular expression on
      r.keys(p, alt('A'), 300);  // Change all
      r.check(p.term.contains("Replaced 2 occurrences"), "Change all replaces every match");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "1 2-one\r\nTwo-one\r\nthree", "regex groups expand in the replacement");
      r.keys(p, ctrl('Z'), 200);
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "1 2 1\r\nTwo 1\r\nthree", "one Undo takes back the whole Change all");
      r.exitCleanly(p);
    }
  }

  // 14. Syntax colours, the on/off option, bracket matching, bookmarks.
  std::printf("syntax colours, brackets, bookmarks\n");
  {
    const fs::path f = r.work / L"hello.cpp";
    r.writeFile(f, "#include <stdio.h>\r\nint main() {\r\n  // greet\r\n  return printf(\"hi\");\r\n}\r\n");
    Pty p(100, 30);
    if (r.launch(p, L"hello.cpp")) {
      // Text starts at column 1, row 2. Borland C++ 3.1 colours on blue.
      r.check(p.term.at(1, 2).fg == 0x55FF55, "#include is preprocessor green");
      r.check(p.term.at(1, 3).fg == 0xFFFFFF && p.term.at(5, 3).fg == 0xFFFF55, "int is white, main stays yellow");
      r.check(p.term.at(3, 4).fg == 0xAAAAAA, "the comment is grey");
      r.check(p.term.at(3, 5).fg == 0xFFFFFF && p.term.at(17, 5).fg == 0x55FFFF, "return is white, the string cyan");
      r.check(p.term.contains("C/C++"), "the status line names the language");
      r.snap(p, "14-syntax-cpp");
      r.keys(p, alt('O') + press('E', 'e'), 250);
      r.keys(p, alt('S'), 100);
      r.keys(p, key(VK_RETURN), 250);
      r.check(p.term.at(1, 2).fg == 0xFFFF55, "Options > Editor turns colouring off");
      r.keys(p, alt('O') + press('E', 'e'), 250);
      r.keys(p, alt('S'), 100);
      r.keys(p, key(VK_RETURN), 250);
      r.check(p.term.at(1, 2).fg == 0x55FF55, "and back on");

      r.keys(p, press(VK_HOME, 0, kCtrl) + key(VK_DOWN) + key(VK_END), 200);  // just after the {
      r.check(p.term.at(12, 3).bg == 0x555555 && p.term.at(1, 6).bg == 0x555555, "the { and its } are highlighted");
      r.keys(p, press(VK_OEM_6, 0x1D, kCtrl), 150);  // Ctrl+]
      r.type(p, "x");

      r.keys(p, press(VK_HOME, 0, kCtrl) + key(VK_DOWN) + key(VK_DOWN), 150);
      r.keys(p, ctrl('K') + press('2', '2'), 200);
      r.check(p.term.contains("Bookmark 2 set"), "Ctrl+K 2 sets a bookmark");
      r.keys(p, press(VK_HOME, 0, kCtrl) + key(VK_RETURN), 150);  // a new first line pushes it down
      r.keys(p, press(VK_END, 0, kCtrl), 100);
      r.keys(p, ctrl('Q') + press('2', '2'), 200);
      r.type(p, "Z");
      r.keys(p, ctrl('Q') + press('5', '5'), 200);
      r.check(p.term.contains("Bookmark 5 isn't set"), "an unset bookmark says so");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "\r\n#include <stdio.h>\r\nint main() {\r\nZ  // greet\r\n  return printf(\"hi\");\r\nx}\r\n",
              "Ctrl+] jumped to the }, and the bookmark followed its line down");
      r.exitCleanly(p);
    }
  }

  // 15. edit.ini: Options are kept, [keys] overrides apply, recent files.
  std::printf("edit.ini: settings kept, key overrides, recent files\n");
  {
    const fs::path ini = r.work / L"edit.ini";
    const fs::path f = r.work / L"keys.txt";
    r.writeFile(f, "ab ab\r\n");
    {
      Pty p(100, 30);
      if (r.launch(p, L"keys.txt")) {
        r.keys(p, alt('O') + press('C', 'c'), 250);
        r.keys(p, key(VK_DOWN) + key(VK_RETURN), 300);
        const std::string text = r.readFile(ini);
        r.check(text.find("theme = dark") != std::string::npos, "choosing Dark is saved to edit.ini");
        r.check(text.find("keys.txt") != std::string::npos, "the opened file is in its recent list");
        r.exitCleanly(p);
      }
    }
    // Key overrides added by hand, as a person would.
    r.writeFile(ini, r.readFile(ini) + "\r\n[keys]\r\nF3 = SearchAgain\r\nCtrl+K X = Exit\r\nF9 = Bogus\r\n");
    {
      Pty p(100, 30);
      if (r.launch(p, L"keys.txt", /*keepConfig*/ true)) {
        r.check(p.term.at(10, 5).bg == 0x1E1E1E, "the theme comes back from edit.ini");
        r.check(p.term.contains("Bogus"), "a bad line in edit.ini is reported");
        r.keys(p, ctrl('F'), 250);
        r.type(p, "ab");
        r.keys(p, key(VK_RETURN), 250);
        r.keys(p, key(VK_F3), 200);  // rebound to Search again
        r.type(p, "X");
        r.keys(p, ctrl('S'), 300);
        r.check(r.readFile(f) == "ab X\r\n", "F3 = SearchAgain from edit.ini works");
        p.send(ctrl('K') + press('X', 'x'));
        DWORD code = 1234;
        r.check(p.waitExit(3000, code) && code == 0, "Ctrl+K X = Exit from edit.ini works");
      }
    }
    {
      Pty p(100, 30);
      if (r.launch(p, L"", /*keepConfig*/ true)) {
        r.keys(p, alt('F'), 250);
        r.check(p.term.contains("1 keys.txt"), "the File menu lists recent files");
        r.snap(p, "15-recent-files");
        r.keys(p, press('1', '1'), 300);
        r.check(p.term.contains("ab X"), "choosing one opens it");
        r.exitCleanly(p);
      }
    }
  }

  // --- M3 part 2 ---

  auto mouse = [](int code, int x, int y, bool down) {
    return "\x1b[<" + std::to_string(code) + ";" + std::to_string(x + 1) + ";" + std::to_string(y + 1) +
           (down ? "M" : "m");
  };

  // 16. Wide characters: CJK and emoji take two cells, and the row stays straight.
  std::printf("wide characters\n");
  {
    const fs::path f = r.work / L"wide.txt";
    r.writeFile(f, "a\xE4\xB8\xAD" "b\xF0\x9F\x98\x80" "c\r\nxyz\r\n");  // a中b😀c
    Pty p(100, 30);
    if (r.launch(p, L"wide.txt")) {
      r.snap(p, "16-wide");
      // Text starts at column 1, row 2.
      r.check(p.term.at(2, 2).ch == U'中' && p.term.at(3, 2).ch == 0 && p.term.at(4, 2).ch == U'b',
              "中 takes two cells and b comes after them");
      r.check(p.term.at(5, 2).ch == 0x1F600 && p.term.at(7, 2).ch == U'c', "the emoji takes two cells too");
      r.check(p.term.at(99, 2).ch == U'▲', "the scroll bar on the right edge stays in its column on that row");
      r.keys(p, key(VK_END), 150);
      r.check(p.term.contains("1:8"), "End puts the cursor at screen column 8 (7 cells of text)");
      r.type(p, "!");
      r.keys(p, key(VK_HOME) + key(VK_RIGHT) + key(VK_RIGHT), 150);
      r.check(p.term.contains("1:4"), "Right steps over the wide character whole");
      r.type(p, "X");
      r.keys(p, key(VK_DOWN), 150);
      r.check(p.term.contains("2:4"), "Down keeps the screen column");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "a\xE4\xB8\xADXb\xF0\x9F\x98\x80" "c!\r\nxyz\r\n", "typing around wide characters saved right");
      r.exitCleanly(p);
    }
  }

  // 17. Column blocks: Alt+Shift+arrows, copy and paste keeping the shape,
  // Alt+drag and Del, Ctrl+K N with Shift+arrows, cut, a terminal paste of a
  // column, and the clipboard window.
  std::printf("column blocks, clipboard window\n");
  {
    const fs::path f = r.work / L"col.txt";
    r.writeFile(f, "abcdef\r\n123456\r\nxy\r\n");
    Pty p(100, 30);
    if (r.launch(p, L"col.txt", false, /*privateClipboard*/ true)) {
      r.keys(p, key(VK_RIGHT), 100);
      r.keys(p, key(VK_DOWN, kAlt | kShift) + key(VK_DOWN, kAlt | kShift), 100);
      r.keys(p, key(VK_RIGHT, kAlt | kShift) + key(VK_RIGHT, kAlt | kShift) + key(VK_RIGHT, kAlt | kShift), 200);
      r.snap(p, "17-column-selection");
      // Lines 0-2, cells 1-3: screen x 2-4, rows 2-4.
      const std::uint32_t sel = 0x00AAAA;
      r.check(p.term.at(2, 2).bg == sel && p.term.at(4, 3).bg == sel && p.term.at(1, 2).bg != sel &&
                  p.term.at(5, 2).bg != sel,
              "Alt+Shift+arrows select a rectangle");
      r.check(p.term.at(3, 4).bg == sel && p.term.at(4, 4).bg == sel, "it reaches past the end of a short line");
      r.keys(p, ctrl('C'), 100);
      r.keys(p, press(VK_HOME, 0, kCtrl) + key(VK_END), 100);
      r.keys(p, ctrl('V'), 200);
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "abcdefbcd\r\n123456234\r\nxy    y\r\n", "a column pastes back as a column");
      r.keys(p, ctrl('Z') + ctrl('S'), 300);
      r.check(r.readFile(f) == "abcdef\r\n123456\r\nxy\r\n", "one Undo takes the whole column paste back");

      r.keys(p, mouse(8, 1, 2, true) + mouse(40, 2, 3, true) + mouse(40, 3, 3, true) + mouse(8, 3, 3, false), 200);
      r.keys(p, key(VK_DELETE), 150);
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "cdef\r\n3456\r\nxy\r\n", "Alt+drag selects a column; Del deletes it");

      r.keys(p, press(VK_HOME, 0, kCtrl) + key(VK_RIGHT, kShift) + key(VK_RIGHT, kShift), 100);
      r.keys(p, ctrl('K') + press('N', 'n'), 150);
      r.check(p.term.contains("Column block"), "Ctrl+K N makes the selection a column block");
      r.keys(p, key(VK_DOWN, kShift), 100);
      r.keys(p, ctrl('X'), 150);
      r.keys(p, press(VK_END, 0, kCtrl), 100);
      r.keys(p, ctrl('V'), 200);
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "ef\r\n56\r\nxy\r\ncd\r\n34", "Shift+Down grew the column; cut and pasted at the end");
      r.keys(p, press(VK_HOME, 0, kCtrl) + key(VK_END), 100);
      p.send("cd\r34");  // the terminal's own paste of the same text, in one burst
      p.settle(300);
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "efcd\r\n5634\r\nxy\r\ncd\r\n34", "a terminal paste of the column's text pastes a column");

      r.keys(p, alt('E'), 200);
      r.check(p.term.contains("Show clipboard"), "the Edit menu has Show clipboard");
      r.keys(p, press('S', 's'), 300);
      r.snap(p, "17-clipboard-window");
      // A second window steps in one cell: its text starts at row 3.
      r.check(p.term.contains("Clipboard") && p.term.row(3).find(U"cd") != std::u32string::npos &&
                  p.term.row(4).find(U"34") != std::u32string::npos,
              "Show clipboard opens a window with the clipboard's text");
      r.type(p, "z");
      p.settle();
      r.check(p.term.contains("read-only"), "the clipboard window is read-only");
      r.keys(p, key(VK_F6), 150);
      r.keys(p, press(VK_HOME, 0, kCtrl) + key(VK_END, kShift) + ctrl('C'), 300);
      r.keys(p, key(VK_F6), 300);
      r.check(p.term.row(3).find(U"efcd") != std::u32string::npos && p.term.row(4).find(U"34") == std::u32string::npos,
              "copying elsewhere updates the clipboard window");
      r.keys(p, ctrl('W'), 200);
      r.check(!p.term.contains("Clipboard"), "it closes like any window, without asking");
      r.exitCleanly(p);
    }
  }

  // 18. Two views of one file: both follow edits; closing one doesn't ask.
  std::printf("new view of the same file\n");
  {
    const fs::path f = r.work / L"view.txt";
    r.writeFile(f, "one\r\ntwo\r\nthree\r\n");
    Pty p(100, 30);
    if (r.launch(p, L"view.txt")) {
      r.keys(p, key(VK_DOWN) + key(VK_DOWN), 100);  // view 1 at the start of "three"
      r.keys(p, ctrl('K') + press('1', '1'), 100);  // and a bookmark there
      r.keys(p, alt('W'), 200);
      r.check(p.term.contains("New view"), "the Window menu has New view");
      r.keys(p, press('V', 'v'), 300);
      r.check(p.term.contains("view.txt:2") && p.term.contains("view.txt:1"), "the titles say :1 and :2");
      r.keys(p, alt('W') + press('T', 't'), 300);
      r.keys(p, press(VK_HOME, 0, kCtrl), 100);
      r.type(p, "new");
      r.keys(p, key(VK_RETURN), 200);
      r.snap(p, "18-two-views");
      int rowsWithNew = 0;
      for (int y = 0; y < 30; ++y) rowsWithNew += p.term.row(y).find(U"new") != std::u32string::npos;
      r.check(rowsWithNew >= 1 && p.term.contains("2:1"), "typing in view 2");
      // Tiled side by side, row 2 is the first text row of both windows.
      const std::u32string r2 = p.term.row(2);
      const std::size_t first = r2.find(U"new");
      r.check(first != std::u32string::npos && r2.find(U"new", first + 3) != std::u32string::npos,
              "the other view shows the change at once");
      r.keys(p, key(VK_F6), 150);  // back to view 1: its cursor moved down with "three"
      r.type(p, "Z");
      r.keys(p, ctrl('Q') + press('1', '1'), 100);
      r.type(p, "Y");
      r.keys(p, ctrl('S'), 300);
      r.check(r.readFile(f) == "new\r\none\r\ntwo\r\nZYthree\r\n", "view 1's cursor and bookmark followed view 2's edit");
      r.keys(p, key(VK_F6), 100);
      r.type(p, "!");
      r.keys(p, ctrl('W'), 250);
      r.check(!p.term.contains("has been modified") && !p.term.contains("view.txt:"),
              "closing one of two views doesn't ask to save; the other drops its :1");
      r.keys(p, alt('W') + press('V', 'v'), 300);
      r.keys(p, alt('X'), 250);
      r.check(p.term.contains("has been modified"), "exit asks about the file");
      p.send(press('N', 'n'));
      DWORD code = 1234;
      r.check(p.waitExit(3000, code) && code == 0, "...once, not once per view");
    }
  }

  // 19. Holding a selection drag below the window keeps scrolling.
  std::printf("drag auto-scroll\n");
  {
    const fs::path f = r.work / L"long.txt";
    std::string text;
    for (int i = 1; i <= 200; ++i) text += "line " + std::to_string(i) + "\r\n";
    r.writeFile(f, text);
    Pty p(100, 30);
    if (r.launch(p, L"long.txt")) {
      // Text rows are 2-27; row 28 is the bottom frame, just outside the text.
      r.keys(p, mouse(0, 1, 2, true) + mouse(32, 5, 20, true) + mouse(32, 10, 28, true), 100);
      p.settle(1200);  // held still: nothing more arrives from the mouse
      r.keys(p, mouse(0, 10, 28, false), 150);
      r.type(p, "X");
      r.keys(p, ctrl('S'), 300);
      const std::string saved = r.readFile(f);
      int next = 0;
      if (saved.rfind("X\r\nline ", 0) == 0) next = std::atoi(saved.c_str() + 8);
      std::printf("  (the selection reached line %d)\n", next - 1);
      r.check(next > 40 && next < 200, "the view kept scrolling while the mouse was held below it");
      r.exitCleanly(p);
    }
  }

  // 20. The last session comes back; Options can turn that off.
  std::printf("restore last session\n");
  {
    std::string many;
    for (int i = 1; i <= 80; ++i) many += "s1 line " + std::to_string(i) + "\r\n";
    r.writeFile(r.work / L"s1.txt", many);
    r.writeFile(r.work / L"s2.txt", "second\r\n");
    {
      Pty p(100, 30);
      if (r.launch(p, L"s1.txt s2.txt")) {
        r.keys(p, key(VK_F5), 150);  // zoom s2
        r.keys(p, key(VK_F6), 150);  // to s1
        r.keys(p, key(VK_NEXT) + key(VK_NEXT) + key(VK_DOWN), 150);
        r.check(p.term.contains("52:1"), "s1's cursor is on line 52");
        r.exitCleanly(p);
        const std::string ini = r.readFile(r.work / L"edit.ini");
        r.check(ini.find("[session]") != std::string::npos && ini.find("s1.txt") != std::string::npos &&
                    ini.find("s2.txt") != std::string::npos,
                "exit writes both windows into edit.ini");
      }
    }
    {
      Pty p(100, 30);
      if (r.launch(p, L"", /*keepConfig*/ true)) {
        r.snap(p, "20-restored");
        r.check(p.term.contains("Reopened 2 windows"), "Edit started with no files reopens them");
        r.check(p.term.contains("s1 line 52") && p.term.contains("52:1"), "s1 is in front, cursor where it was");
        r.keys(p, key(VK_F6), 150);
        r.check(p.term.contains("[↕]") && p.term.contains("second"), "s2 is still zoomed");
        r.keys(p, alt('O') + press('E', 'e'), 250);
        r.check(p.term.contains("Reopen files from last time"), "Options > Editor has the setting");
        r.keys(p, alt('R'), 100);
        r.keys(p, key(VK_RETURN), 250);
        r.exitCleanly(p);
        const std::string ini = r.readFile(r.work / L"edit.ini");
        r.check(ini.find("restore = no") != std::string::npos && ini.find("window =") == std::string::npos,
                "turned off, nothing is kept");
      }
    }
    {
      Pty p(100, 30);
      if (r.launch(p, L"", /*keepConfig*/ true)) {
        r.check(p.term.contains("NONAME00.TXT") && !p.term.contains("s1.txt"), "and nothing is reopened");
        r.exitCleanly(p);
      }
    }
  }

  // 21. Closing the console with unsaved changes: recovery files, offered back.
  std::printf("recovery after the console is closed\n");
  {
    const fs::path f = r.work / L"rec.txt";
    const fs::path rec = r.work / L"rec.txt.edit-recover";
    const fs::path recNew = r.work / L"NONAME00.TXT.edit-recover";
    r.writeFile(f, "saved\r\n");
    {
      Pty p(100, 30);
      if (r.launch(p, L"rec.txt")) {
        r.type(p, "X");
        r.keys(p, ctrl('N'), 150);
        r.type(p, "new");
        p.settle(200);
        p.closeConsole();
        DWORD code = 1234;
        r.check(p.waitExit(6000, code), "closing the console ends Edit");
        r.check(r.readFile(rec) == "Xsaved\r\n", "the unsaved text went to rec.txt.edit-recover");
        r.check(r.readFile(recNew) == "new", "an unsaved new file went beside edit.ini");
        r.check(r.readFile(f) == "saved\r\n", "the file itself wasn't touched");
        r.check(r.readFile(r.work / L"edit.ini").find("rec.txt") != std::string::npos, "the session was kept too");
      }
    }
    {
      Pty p(100, 30);
      if (r.launch(p, L"", /*keepConfig*/ true)) {
        r.snap(p, "21-recover-prompt");
        r.check(p.term.contains("rec.txt had changes") && p.term.contains("Discard"), "reopening offers the recovery");
        r.keys(p, press('R', 'r'), 400);
        r.check(!fs::exists(rec, ec) && !fs::exists(recNew, ec), "both recovery files are used up");
        r.check(p.term.contains("NONAME00.TXT") && p.term.contains("new"), "the new file is back, in a NONAME window");
        r.keys(p, ctrl('S'), 300);
        r.type(p, "recovered-new.txt");
        r.keys(p, key(VK_RETURN), 300);
        r.check(r.readFile(r.work / L"recovered-new.txt") == "new", "and it can be saved");
        r.keys(p, key(VK_F6), 150);
        r.check(p.term.contains("Xsaved"), "rec.txt shows the recovered text");
        r.keys(p, ctrl('S'), 300);
        r.check(r.readFile(f) == "Xsaved\r\n", "saving keeps it");
        r.keys(p, ctrl('Z') + ctrl('S'), 300);
        r.check(r.readFile(f) == "saved\r\n", "Ctrl+Z goes back to the file as it was saved");
        r.exitCleanly(p);
      }
    }
    r.writeFile(rec, "junk\r\n");
    {
      Pty p(100, 30);
      if (r.launch(p, L"rec.txt")) {
        r.keys(p, press('D', 'd'), 300);
        r.check(!fs::exists(rec, ec) && p.term.contains("saved") && !p.term.contains("junk"),
                "Discard opens the file as saved and deletes the recovery file");
        r.exitCleanly(p);
      }
    }
    r.writeFile(rec, "junk\r\n");
    {
      Pty p(100, 30);
      if (r.launch(p, L"rec.txt")) {
        r.keys(p, key(VK_ESCAPE), 300);
        r.check(fs::exists(rec, ec) && p.term.contains("NONAME00.TXT") && !p.term.contains("rec.txt"),
                "Cancel leaves the file closed and the recovery file for next time");
        r.exitCleanly(p);
      }
      fs::remove(rec, ec);
    }
  }

  // The README's screenshots: real code tiled side by side, a menu open in
  // the classic theme and the Find dialog in the dark one. Each is written as
  // a page of its own (build\pty\readme-*.html) for a browser to turn into a
  // PNG; see tests\readme-shots.ps1.
  std::printf("README screenshots\n");
  {
    r.writeFile(r.work / L"demo.cpp", R"cpp(// The desktop, in miniature.
#include <cstdio>
#include <string>
#include <vector>

struct Window {
  std::string title;
  int x, y, w, h;
  bool zoomed = false;
};

int main() {
  std::vector<Window> desk{{"NOTES.TXT", 0, 1, 40, 12},
                           {"MAIN.CPP", 40, 1, 40, 12}};
  for (const Window& win : desk) {
    std::printf("%-10s %dx%d\n", win.title.c_str(), win.w, win.h);
  }
  /* F5 zooms a window, F6 goes to the next. */
  return 0;
}
)cpp");
    r.writeFile(r.work / L"words.py", R"py("""Count the words in a file, like wc -w."""
import sys
from collections import Counter


def count_words(path):
    with open(path, encoding="utf-8") as f:
        words = f.read().split()
    return Counter(w.lower() for w in words)


if __name__ == "__main__":
    top = count_words(sys.argv[1]).most_common(5)
    for word, n in top:
        print(f"{n:6}  {word}")
    print("total", sum(n for _, n in top), True)
)py");
    const std::string head =
        "<!doctype html><meta charset=\"utf-8\"><title>Edit</title><style>html,body{margin:0;background:#000}"
        ".term{margin:0;font-family:'Cascadia Mono',Consolas,monospace;font-size:16px;line-height:1.15;"
        "display:inline-block}</style>\n";
    {
      Pty p(120, 30);
      if (r.launch(p, L"demo.cpp words.py")) {
        r.keys(p, alt('W'), 200);
        r.keys(p, press('T', 't'), 250);  // Tile
        r.keys(p, key(VK_F6), 150);       // to demo.cpp
        for (int i = 0; i < 14; ++i) p.send(key(VK_DOWN));  // to the for line
        r.keys(p, key(VK_END), 150);      // just after its "{": the braces light up
        r.keys(p, alt('S'), 250);         // the Search menu, dropped
        r.check(p.term.contains("int main() {") && p.term.contains("words.py") && p.term.contains("Search again"),
                "README shot (classic): both files tiled, Search menu open");
        r.snap(p, "readme-classic");
        std::ofstream(r.out / L"readme-classic.html", std::ios::binary) << head << p.term.html();
        r.keys(p, key(VK_ESCAPE) + key(VK_ESCAPE), 150);
        r.exitCleanly(p);
      }
    }
    {
      Pty p(120, 30);
      if (r.launch(p, L"--theme=dark demo.cpp words.py")) {
        r.keys(p, alt('W'), 200);
        r.keys(p, press('T', 't'), 250);
        r.keys(p, ctrl('F'), 250);
        r.type(p, "count_words");
        p.settle(200);
        r.check(p.term.contains("Find Text") && p.term.contains("count_words"), "README shot (dark): Find dialog");
        r.snap(p, "readme-dark");
        std::ofstream(r.out / L"readme-dark.html", std::ios::binary) << head << p.term.html();
        r.keys(p, key(VK_ESCAPE), 150);
        r.exitCleanly(p);
      }
    }
  }

  r.check(fs::exists(realIni, ec) == realExisted && (!realExisted || fs::last_write_time(realIni, ec) == realTime),
          "the real %APPDATA%\\Edit\\edit.ini was never touched");
  r.check(fs::exists(portableIni, ec) == portableExisted, "no edit.ini was left beside edit.exe");

  std::ofstream html(r.out / L"snapshots.html", std::ios::binary);
  html << "<!doctype html><meta charset=\"utf-8\"><title>Edit snapshots</title>"
          "<style>body{background:#222;color:#ddd;font-family:sans-serif}"
          ".term{font-family:Consolas,'Cascadia Mono',monospace;font-size:14px;line-height:1.15;display:inline-block}"
          "</style>\n"
       << r.page;

  std::printf("%d checks, %d failed\n", r.checks, r.failures);
  return r.failures == 0 ? 0 : 1;
}
