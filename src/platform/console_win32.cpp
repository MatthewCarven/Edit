// Windows console back end.
//
// Input comes from ReadConsoleInputW (key and mouse records). Output is VT
// escape sequences with 24-bit colour written by WriteConsoleW, so the Borland
// palette shows exactly, whatever colour scheme the terminal uses. Works in
// Windows Terminal and in the classic console host on Windows 10 1809+.

#include <windows.h>

#include <cstdlib>
#include <deque>
#include <exception>
#include <string>
#include <vector>

#include "platform/console.h"
#include "util/utf.h"

namespace plat {

namespace {

// Control characters drawn as their code page 437 glyphs, as DOS did, so a
// stray byte in a file is visible and can never reach the terminal raw.
constexpr char32_t kCp437Low[32] = {
    U'·', U'☺', U'☻', U'♥', U'♦', U'♣', U'♠', U'•', U'◘', U'○', U'◙', U'♂', U'♀', U'♪', U'♫', U'☼',
    U'►', U'◄', U'↕', U'‼', U'¶', U'§', U'▬', U'↨', U'↑', U'↓', U'→', U'←', U'∟', U'↔', U'▲', U'▼',
};

char32_t displayable(char32_t c) {
  if (c == 0) return U' ';  // never reached for a wide char's right half, which is skipped
  if (c < 0x20) return kCp437Low[c];
  if (c == 0x7F) return U'⌂';
  if (c >= 0x80 && c < 0xA0) return U'¿';
  if ((c >= 0xD800 && c <= 0xDFFF) || c > 0x10FFFF) return 0xFFFD;
  return c;
}

void appendChar(std::wstring& o, char32_t c) {
  if (c >= 0x10000) {
    c -= 0x10000;
    o.push_back(static_cast<wchar_t>(0xD800 + (c >> 10)));
    o.push_back(static_cast<wchar_t>(0xDC00 + (c & 0x3FF)));
  } else {
    o.push_back(static_cast<wchar_t>(c));
  }
}

void appendNum(std::wstring& o, unsigned v) { o += std::to_wstring(v); }

void appendCup(std::wstring& o, int y, int x) {
  o += L"\x1b[";
  appendNum(o, static_cast<unsigned>(y + 1));
  o += L';';
  appendNum(o, static_cast<unsigned>(x + 1));
  o += L'H';
}

void appendSgr(std::wstring& o, std::uint32_t fg, std::uint32_t bg) {
  o += L"\x1b[38;2;";
  appendNum(o, (fg >> 16) & 0xFF);
  o += L';';
  appendNum(o, (fg >> 8) & 0xFF);
  o += L';';
  appendNum(o, fg & 0xFF);
  o += L";48;2;";
  appendNum(o, (bg >> 16) & 0xFF);
  o += L';';
  appendNum(o, (bg >> 8) & 0xFF);
  o += L';';
  appendNum(o, bg & 0xFF);
  o += L'm';
}

bool isTextKey(const tv::KeyEvent& k) {
  if (k.ch != 0) return true;
  return (k.code == tv::kEnter || k.code == tv::kTab) && (k.mods & (tv::ModCtrl | tv::ModAlt)) == 0;
}

char32_t textOf(const tv::KeyEvent& k) {
  if (k.ch) return k.ch;
  return k.code == tv::kEnter ? U'\n' : U'\t';
}

}  // namespace

struct Console::Impl {
  HANDLE in = INVALID_HANDLE_VALUE;
  HANDLE out = INVALID_HANDLE_VALUE;
  DWORD oldInMode = 0;
  DWORD oldOutMode = 0;
  bool modesSaved = false;
  bool isOpen = false;
  std::wstring oldTitle;

  std::deque<tv::Event> queue;
  tv::ScreenBuffer prev;
  bool full = true;
  int lastW = 0, lastH = 0;
  int winLeft = 0, winTop = 0;

  // Cursor state last sent, so an idle frame writes nothing at all.
  bool cursorShown = false;
  int cursorX = -1, cursorY = -1;
  int cursorStyle = -1;

  DWORD prevButtons = 0;
  ULONGLONG lastClickTime = 0;
  int lastClickX = -1, lastClickY = -1, clickCount = 0;
  wchar_t pendingHigh = 0;

  void write(const std::wstring& s);
  void restore();
  void querySize(int& w, int& h);
  void checkResize();
  void readBatch(std::vector<INPUT_RECORD>& recs);
  void translate(const std::vector<INPUT_RECORD>& recs, std::vector<tv::Event>& evs);
  void translateKey(const KEY_EVENT_RECORD& k, std::vector<tv::Event>& evs);
  void translateMouse(const MOUSE_EVENT_RECORD& m, std::vector<tv::Event>& evs);
  void readAvailable();
};

namespace {

Console::Impl* g_active = nullptr;

// The console's close (its X, a terminal tab closing) arrives on a thread
// Windows makes for it. That thread only sets g_closing and waits for
// g_closeDone, which the main thread sets once it has saved what it must
// (Console::exitAfterClose). Windows ends the process about five seconds
// after the close, or as soon as the handler returns.
HANDLE g_closing = nullptr;
HANDLE g_closeDone = nullptr;

BOOL WINAPI ctrlHandler(DWORD type) {
  switch (type) {
    case CTRL_C_EVENT:
    case CTRL_BREAK_EVENT:
      return TRUE;  // never let a stray Ctrl+Break kill unsaved work
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
      if (g_closing && g_closeDone) {
        SetEvent(g_closing);
        WaitForSingleObject(g_closeDone, 4500);
      }
      return FALSE;
    default:
      return FALSE;
  }
}

LONG WINAPI crashFilter(EXCEPTION_POINTERS*) {
  if (g_active) g_active->restore();
  return EXCEPTION_CONTINUE_SEARCH;
}

void onTerminate() {
  if (g_active) g_active->restore();
  std::abort();
}

}  // namespace

void Console::Impl::write(const std::wstring& s) {
  std::size_t pos = 0;
  while (pos < s.size()) {
    std::size_t n = std::min<std::size_t>(s.size() - pos, 16384);
    if (pos + n < s.size() && IS_HIGH_SURROGATE(s[pos + n - 1])) --n;
    DWORD written = 0;
    if (!WriteConsoleW(out, s.data() + pos, static_cast<DWORD>(n), &written, nullptr) || written == 0) break;
    pos += written;
  }
}

void Console::Impl::restore() {
  if (!isOpen) return;
  isOpen = false;
  write(L"\x1b[0m\x1b[?7h\x1b[0 q\x1b[?25h\x1b[?1049l");
  if (modesSaved) {
    DWORD inMode = oldInMode;
    if (inMode & ENABLE_QUICK_EDIT_MODE) inMode |= ENABLE_EXTENDED_FLAGS;
    SetConsoleMode(in, inMode);
    SetConsoleMode(out, oldOutMode);
  }
  if (!oldTitle.empty()) SetConsoleTitleW(oldTitle.c_str());
}

void Console::Impl::querySize(int& w, int& h) {
  CONSOLE_SCREEN_BUFFER_INFO csbi;
  if (GetConsoleScreenBufferInfo(out, &csbi)) {
    w = csbi.srWindow.Right - csbi.srWindow.Left + 1;
    h = csbi.srWindow.Bottom - csbi.srWindow.Top + 1;
    winLeft = csbi.srWindow.Left;
    winTop = csbi.srWindow.Top;
  } else {
    w = 80;
    h = 25;
  }
}

void Console::Impl::checkResize() {
  int w, h;
  querySize(w, h);
  if (w != lastW || h != lastH) {
    lastW = w;
    lastH = h;
    full = true;
    tv::Event e;
    e.type = tv::EventType::Resize;
    queue.push_back(e);
  }
}

void Console::Impl::readBatch(std::vector<INPUT_RECORD>& recs) {
  for (;;) {
    DWORD n = 0;
    if (!GetNumberOfConsoleInputEvents(in, &n) || n == 0) break;
    const std::size_t old = recs.size();
    recs.resize(old + n);
    DWORD got = 0;
    if (!ReadConsoleInputW(in, recs.data() + old, n, &got)) {
      recs.resize(old);
      break;
    }
    recs.resize(old + got);
    if (recs.size() > 200000) break;
  }
}

void Console::Impl::translateKey(const KEY_EVENT_RECORD& k, std::vector<tv::Event>& evs) {
  const WORD vk = k.wVirtualKeyCode;
  const wchar_t wc = k.uChar.UnicodeChar;
  const DWORD st = k.dwControlKeyState;
  const bool ctrl = st & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED);
  const bool alt = st & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED);
  const bool shift = st & SHIFT_PRESSED;
  // AltGr arrives as Right Alt + Left Ctrl. If it produced a character, it's typing.
  const bool altGr = (st & RIGHT_ALT_PRESSED) && (st & LEFT_CTRL_PRESSED) && wc >= 0x20;
  const int repeat = k.wRepeatCount > 0 ? k.wRepeatCount : 1;

  auto push = [&](tv::KeyEvent ke) {
    for (int i = 0; i < repeat; ++i) {
      tv::Event e;
      e.type = tv::EventType::Key;
      e.key = ke;
      evs.push_back(e);
    }
  };

  if (!k.bKeyDown) {
    // Alt+numpad composition delivers its character on the Alt key-up.
    if (vk == VK_MENU && wc >= 0x20) {
      tv::KeyEvent ke;
      ke.ch = wc;
      push(ke);
    }
    return;
  }

  tv::KeyEvent ke;
  ke.mods = static_cast<std::uint8_t>((shift ? tv::ModShift : 0) | (ctrl ? tv::ModCtrl : 0) | (alt ? tv::ModAlt : 0));

  std::uint16_t special = 0;
  switch (vk) {
    case VK_RETURN: special = tv::kEnter; break;
    case VK_TAB: special = tv::kTab; break;
    case VK_BACK: special = tv::kBackspace; break;
    case VK_ESCAPE: special = tv::kEscape; break;
    case VK_UP: special = tv::kUp; break;
    case VK_DOWN: special = tv::kDown; break;
    case VK_LEFT: special = tv::kLeft; break;
    case VK_RIGHT: special = tv::kRight; break;
    case VK_HOME: special = tv::kHome; break;
    case VK_END: special = tv::kEnd; break;
    case VK_PRIOR: special = tv::kPgUp; break;
    case VK_NEXT: special = tv::kPgDn; break;
    case VK_INSERT: special = tv::kInsert; break;
    case VK_DELETE: special = tv::kDelete; break;
    case VK_SHIFT:
    case VK_CONTROL:
    case VK_MENU:
    case VK_LWIN:
    case VK_RWIN:
    case VK_CAPITAL:
    case VK_NUMLOCK:
    case VK_SCROLL:
    case VK_APPS:
      return;  // a modifier on its own
    default:
      if (vk >= VK_F1 && vk <= VK_F12) special = static_cast<std::uint16_t>(tv::kF1 + (vk - VK_F1));
      break;
  }
  if (special) {
    ke.code = special;
    push(ke);
    return;
  }

  if (wc >= 0x20 && wc != 0x7F && (!(ctrl || alt) || altGr)) {
    char32_t ch = wc;
    if (wc >= 0xD800 && wc <= 0xDBFF) {
      pendingHigh = wc;
      return;
    }
    if (wc >= 0xDC00 && wc <= 0xDFFF) {
      if (!pendingHigh) return;
      ch = 0x10000 + ((static_cast<char32_t>(pendingHigh) - 0xD800) << 10) + (wc - 0xDC00);
      pendingHigh = 0;
    }
    ke.ch = ch;
    ke.mods = shift ? tv::ModShift : tv::ModNone;
    if (vk >= 'A' && vk <= 'Z') ke.code = vk;
    push(ke);
    return;
  }

  // A command chord: Ctrl and/or Alt with an ordinary key.
  std::uint16_t code = 0;
  if ((vk >= 'A' && vk <= 'Z') || (vk >= '0' && vk <= '9')) {
    code = vk;
  } else if (vk == VK_SPACE) {
    code = ' ';
  } else {
    UINT c = MapVirtualKeyW(vk, MAPVK_VK_TO_CHAR) & 0x7FFF;
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c > 0x20 && c < 0x7F) code = static_cast<std::uint16_t>(c);
  }
  if (!code) return;
  ke.code = code;
  push(ke);
}

void Console::Impl::translateMouse(const MOUSE_EVENT_RECORD& m, std::vector<tv::Event>& evs) {
  const int x = m.dwMousePosition.X - winLeft;
  const int y = m.dwMousePosition.Y - winTop;
  const DWORD st = m.dwControlKeyState;
  const std::uint8_t mods =
      static_cast<std::uint8_t>(((st & SHIFT_PRESSED) ? tv::ModShift : 0) |
                                ((st & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) ? tv::ModCtrl : 0) |
                                ((st & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) ? tv::ModAlt : 0));

  auto make = [&](tv::MouseKind kind) {
    tv::Event e;
    e.type = tv::EventType::Mouse;
    e.mouse.kind = kind;
    e.mouse.x = x;
    e.mouse.y = y;
    e.mouse.mods = mods;
    return e;
  };

  if (m.dwEventFlags & MOUSE_WHEELED) {
    tv::Event e = make(tv::MouseKind::Wheel);
    e.mouse.wheel = static_cast<short>(HIWORD(m.dwButtonState)) > 0 ? -1 : 1;
    e.mouse.buttons = static_cast<std::uint8_t>(prevButtons);
    evs.push_back(e);
    return;
  }
  if (m.dwEventFlags & MOUSE_HWHEELED) return;

  // The low three bits are left, right, middle: the same as ours.
  const DWORD buttons = m.dwButtonState & 0x7;
  const DWORD changed = buttons ^ prevButtons;
  prevButtons = buttons;
  for (DWORD b : {1u, 2u, 4u}) {
    if (!(changed & b)) continue;
    const bool down = buttons & b;
    tv::Event e = make(down ? tv::MouseKind::Down : tv::MouseKind::Up);
    e.mouse.button = static_cast<std::uint8_t>(b);
    e.mouse.buttons = static_cast<std::uint8_t>(buttons);
    if (down && b == 1) {
      const ULONGLONG now = GetTickCount64();
      if (now - lastClickTime <= GetDoubleClickTime() && x == lastClickX && y == lastClickY) {
        clickCount = clickCount % 3 + 1;
      } else {
        clickCount = 1;
      }
      lastClickTime = now;
      lastClickX = x;
      lastClickY = y;
      e.mouse.clicks = clickCount;
    }
    evs.push_back(e);
  }
  if (!changed && (m.dwEventFlags & MOUSE_MOVED) && buttons) {
    tv::Event e = make(tv::MouseKind::Move);
    e.mouse.buttons = static_cast<std::uint8_t>(buttons);
    evs.push_back(e);
  }
}

void Console::Impl::translate(const std::vector<INPUT_RECORD>& recs, std::vector<tv::Event>& evs) {
  for (const INPUT_RECORD& r : recs) {
    if (r.EventType == KEY_EVENT) {
      translateKey(r.Event.KeyEvent, evs);
    } else if (r.EventType == MOUSE_EVENT) {
      translateMouse(r.Event.MouseEvent, evs);
    }
  }
}

namespace {

bool allText(const std::vector<tv::Event>& evs) {
  for (const auto& e : evs) {
    if (e.type != tv::EventType::Key || !isTextKey(e.key)) return false;
  }
  return true;
}

std::u32string collectText(const std::vector<tv::Event>& evs) {
  std::u32string s;
  for (const auto& e : evs) s.push_back(textOf(e.key));
  return s;
}

// Windows Terminal (and conhost's own paste) deliver pasted text as a burst of
// key presses, all in one read. A person can't type two different characters
// between two reads, so a burst like that is treated as one paste: inserted
// as is, with no auto-indent, and undone in one step.
bool looksLikePaste(const std::vector<tv::Event>& evs) {
  if (evs.size() < 2 || !allText(evs)) return false;
  const char32_t first = textOf(evs.front().key);
  for (const auto& e : evs) {
    if (textOf(e.key) != first) return true;
  }
  return false;  // one key held down, not a paste
}

}  // namespace

void Console::Impl::readAvailable() {
  std::vector<INPUT_RECORD> recs;
  readBatch(recs);
  std::vector<tv::Event> evs;
  translate(recs, evs);
  if (!looksLikePaste(evs)) {
    for (auto& e : evs) queue.push_back(std::move(e));
    return;
  }

  // A long paste can straddle several reads: keep collecting while more text
  // keeps arriving within a few milliseconds.
  std::u32string text = collectText(evs);
  std::vector<tv::Event> after;
  for (int i = 0; i < 200; ++i) {
    if (WaitForSingleObject(in, 15) != WAIT_OBJECT_0) break;
    std::vector<INPUT_RECORD> more;
    readBatch(more);
    std::vector<tv::Event> mevs;
    translate(more, mevs);
    if (mevs.empty()) continue;
    if (allText(mevs)) {
      text += collectText(mevs);
    } else {
      after = std::move(mevs);
      break;
    }
  }
  tv::Event e;
  e.type = tv::EventType::Paste;
  e.text = std::move(text);
  queue.push_back(std::move(e));
  for (auto& a : after) queue.push_back(std::move(a));
}

Console::Console() : impl_(std::make_unique<Impl>()) {}

Console::~Console() { close(); }

bool Console::open(std::u32string& error) {
  Impl& d = *impl_;
  d.in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                     OPEN_EXISTING, 0, nullptr);
  d.out = CreateFileW(L"CONOUT$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                      OPEN_EXISTING, 0, nullptr);
  if (d.in == INVALID_HANDLE_VALUE || d.out == INVALID_HANDLE_VALUE ||
      !GetConsoleMode(d.in, &d.oldInMode) || !GetConsoleMode(d.out, &d.oldOutMode)) {
    error = U"Edit needs a console window (Windows Terminal, or the classic console).";
    return false;
  }
  d.modesSaved = true;

  // Raw input: no line editing, no echo, Ctrl+C as a key, mouse on, and
  // Quick Edit off so clicks reach us instead of starting a selection.
  if (!SetConsoleMode(d.in, ENABLE_WINDOW_INPUT | ENABLE_MOUSE_INPUT | ENABLE_EXTENDED_FLAGS)) {
    error = U"Couldn't set the console's input mode.";
    return false;
  }
  if (!SetConsoleMode(d.out, ENABLE_PROCESSED_OUTPUT | ENABLE_VIRTUAL_TERMINAL_PROCESSING |
                                 DISABLE_NEWLINE_AUTO_RETURN)) {
    SetConsoleMode(d.in, d.oldInMode);
    error = U"This console doesn't understand VT sequences (Edit needs Windows 10 1809 or later).";
    return false;
  }

  wchar_t title[1024] = {};
  if (GetConsoleTitleW(title, 1024)) d.oldTitle = title;

  d.isOpen = true;
  g_active = &d;
  if (!g_closing) g_closing = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  if (!g_closeDone) g_closeDone = CreateEventW(nullptr, TRUE, FALSE, nullptr);
  SetConsoleCtrlHandler(ctrlHandler, TRUE);
  SetUnhandledExceptionFilter(crashFilter);
  std::set_terminate(onTerminate);

  // Alternate screen (the shell's screen comes back on exit), no autowrap,
  // hidden cursor until the first frame places it.
  d.write(L"\x1b[?1049h\x1b[?7l\x1b[?25l\x1b[0m\x1b[2J");
  d.querySize(d.lastW, d.lastH);
  return true;
}

void Console::close() {
  Impl& d = *impl_;
  d.restore();
  if (g_active == &d) {
    SetConsoleCtrlHandler(ctrlHandler, FALSE);
    g_active = nullptr;
  }
  if (d.in != INVALID_HANDLE_VALUE) CloseHandle(d.in);
  if (d.out != INVALID_HANDLE_VALUE) CloseHandle(d.out);
  d.in = d.out = INVALID_HANDLE_VALUE;
}

void Console::size(int& w, int& h) { impl_->querySize(w, h); }

bool Console::poll(tv::Event& e, int timeoutMs) {
  Impl& d = *impl_;
  auto closing = [&] {
    if (!g_closing || WaitForSingleObject(g_closing, 0) != WAIT_OBJECT_0) return false;
    e = tv::Event{};
    e.type = tv::EventType::Close;
    return true;
  };
  if (closing()) return true;
  if (d.queue.empty()) {
    const HANDLE handles[2] = {d.in, g_closing};
    const DWORD n = g_closing ? 2 : 1;
    const DWORD wait =
        WaitForMultipleObjects(n, handles, FALSE, timeoutMs < 0 ? INFINITE : static_cast<DWORD>(timeoutMs));
    if (wait == WAIT_OBJECT_0 + 1 && closing()) return true;
    if (wait == WAIT_OBJECT_0) d.readAvailable();
    d.checkResize();
  }
  if (d.queue.empty()) return false;
  e = std::move(d.queue.front());
  d.queue.pop_front();
  return true;
}

void Console::present(const tv::ScreenBuffer& sb, bool cursorVisible, int cx, int cy, CursorShape shape) {
  Impl& d = *impl_;
  const int w = sb.width();
  const int h = sb.height();
  const bool full = d.full || d.prev.width() != w || d.prev.height() != h;

  std::wstring cells;
  if (full) cells.reserve(static_cast<std::size_t>(w) * h * 4);
  std::uint32_t fg = 0xFFFFFFFF, bg = 0xFFFFFFFF;
  for (int y = 0; y < h; ++y) {
    int x = 0;
    while (x < w) {
      if (!full && sb.at(x, y) == d.prev.at(x, y)) {
        ++x;
        continue;
      }
      // Extend the run over short unchanged gaps: cheaper than a new cursor move.
      int lastChanged = x;
      for (int i = x + 1; i < w && i - lastChanged <= 4; ++i) {
        if (full || !(sb.at(i, y) == d.prev.at(i, y))) lastChanged = i;
      }
      // A wide character is written whole: start at its left half, and take
      // its right half along when the run ends on its left one.
      const int start = (sb.at(x, y).ch == 0 && x > 0) ? x - 1 : x;
      if (lastChanged + 1 < w && sb.at(lastChanged + 1, y).ch == 0) ++lastChanged;
      appendCup(cells, y, start);
      for (int i = start; i <= lastChanged; ++i) {
        const tv::Cell& c = sb.at(i, y);
        if (c.ch == 0) continue;  // the right half of the wide character just written
        if (c.fg != fg || c.bg != bg) {
          appendSgr(cells, c.fg, c.bg);
          fg = c.fg;
          bg = c.bg;
        }
        appendChar(cells, displayable(c.ch));
      }
      x = lastChanged + 1;
    }
  }

  const bool show = cursorVisible && cx >= 0 && cy >= 0 && cx < w && cy < h;
  const int style = shape == CursorShape::Block ? 1 : 3;  // blinking block / underline
  const bool cursorSame = show == d.cursorShown && (!show || (cx == d.cursorX && cy == d.cursorY && style == d.cursorStyle));
  if (cells.empty() && cursorSame) return;

  std::wstring o;
  o.reserve(cells.size() + 64);
  o += L"\x1b[?25l";
  o += cells;
  o += L"\x1b[0m";
  if (show) {
    if (style != d.cursorStyle) {
      o += L"\x1b[";
      appendNum(o, static_cast<unsigned>(style));
      o += L" q";
      d.cursorStyle = style;
    }
    appendCup(o, cy, cx);
    o += L"\x1b[?25h";
  }
  d.cursorShown = show;
  d.cursorX = cx;
  d.cursorY = cy;
  d.write(o);
  d.prev = sb;
  d.full = false;
}

void Console::invalidate() { impl_->full = true; }

void Console::exitAfterClose() {
  impl_->restore();  // the handler stays registered: it is still waiting on g_closeDone
  if (g_closeDone) SetEvent(g_closeDone);
  ExitProcess(0);
}

void Console::setTitle(std::u32string_view title) {
  SetConsoleTitleW(utf::toWide(title).c_str());
}

// --- clipboard ---

namespace {

// The clipboard wants an owner window; a hidden message-only one will do.
HWND clipboardOwner() {
  static HWND hwnd = CreateWindowExW(0, L"STATIC", L"Edit clipboard", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                     GetModuleHandleW(nullptr), nullptr);
  return hwnd;
}

bool openClipboard() {
  for (int i = 0; i < 20; ++i) {
    if (OpenClipboard(clipboardOwner())) return true;
    Sleep(10);  // another program has it open; it's usually brief
  }
  return false;
}

// EDIT_CLIPBOARD=private: a clipboard inside Edit only.
struct PrivateClipboard {
  bool on = false;
  std::u32string text;
  std::uint32_t sequence = 1;
  PrivateClipboard() {
    wchar_t buf[16];
    const DWORD n = GetEnvironmentVariableW(L"EDIT_CLIPBOARD", buf, 16);
    on = n > 0 && n < 16 && _wcsicmp(buf, L"private") == 0;
  }
};

PrivateClipboard& privateClipboard() {
  static PrivateClipboard p;
  return p;
}

}  // namespace

bool clipboardSet(std::u32string_view text) {
  if (PrivateClipboard& p = privateClipboard(); p.on) {
    p.text = text;
    ++p.sequence;
    return true;
  }
  std::u32string crlf;
  crlf.reserve(text.size() + text.size() / 16);
  for (char32_t c : text) {
    if (c == U'\n') {
      crlf += U"\r\n";
    } else {
      crlf.push_back(c);
    }
  }
  const std::wstring w = utf::toWide(crlf);
  if (!openClipboard()) return false;
  EmptyClipboard();
  const SIZE_T bytes = (w.size() + 1) * sizeof(wchar_t);
  HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, bytes);
  bool ok = false;
  if (h) {
    if (void* p = GlobalLock(h)) {
      memcpy(p, w.c_str(), bytes);
      GlobalUnlock(h);
      ok = SetClipboardData(CF_UNICODETEXT, h) != nullptr;
    }
    if (!ok) GlobalFree(h);
  }
  CloseClipboard();
  return ok;
}

bool clipboardGet(std::u32string& text) {
  text.clear();
  if (const PrivateClipboard& p = privateClipboard(); p.on) {
    text = p.text;
    return true;
  }
  if (!openClipboard()) return false;
  bool ok = false;
  if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
    if (const auto* p = static_cast<const wchar_t*>(GlobalLock(h))) {
      const std::size_t maxLen = GlobalSize(h) / sizeof(wchar_t);
      const std::wstring w(p, wcsnlen(p, maxLen));
      GlobalUnlock(h);
      const std::u32string raw = utf::fromWide(w);
      text.reserve(raw.size());
      for (std::size_t i = 0; i < raw.size(); ++i) {
        if (raw[i] == U'\r') {
          if (i + 1 < raw.size() && raw[i + 1] == U'\n') ++i;
          text.push_back(U'\n');
        } else {
          text.push_back(raw[i]);
        }
      }
      ok = true;
    }
  }
  CloseClipboard();
  return ok;
}

bool clipboardHasText() {
  if (const PrivateClipboard& p = privateClipboard(); p.on) return !p.text.empty();
  return IsClipboardFormatAvailable(CF_UNICODETEXT) != 0;
}

std::uint32_t clipboardSequence() {
  if (const PrivateClipboard& p = privateClipboard(); p.on) return p.sequence;
  return GetClipboardSequenceNumber();
}

// --- directories ---

bool listDirectory(const std::filesystem::path& dir, std::vector<DirEntry>& out, std::u32string& error) {
  out.clear();
  std::wstring pattern = dir.wstring();
  if (!pattern.empty() && pattern.back() != L'\\' && pattern.back() != L'/') pattern += L'\\';
  pattern += L'*';
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr,
                              FIND_FIRST_EX_LARGE_FETCH);
  if (h == INVALID_HANDLE_VALUE) {
    const DWORD e = GetLastError();
    if (e == ERROR_FILE_NOT_FOUND || e == ERROR_NO_MORE_FILES) return true;  // an empty drive
    error = e == ERROR_ACCESS_DENIED ? U"Access is denied." : e == ERROR_PATH_NOT_FOUND ? U"No such folder."
                                                                                       : U"Can't read that folder.";
    return false;
  }
  do {
    const std::wstring name = fd.cFileName;
    if (name == L"." || name == L"..") continue;
    if (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) continue;
    DirEntry d;
    d.name = utf::fromWide(name);
    d.dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    d.size = (static_cast<std::uint64_t>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
    const std::uint64_t ft =
        (static_cast<std::uint64_t>(fd.ftLastWriteTime.dwHighDateTime) << 32) | fd.ftLastWriteTime.dwLowDateTime;
    d.mtime = static_cast<std::int64_t>(ft / 10000000ULL) - 11644473600LL;
    out.push_back(std::move(d));
  } while (FindNextFileW(h, &fd));
  FindClose(h);
  return true;
}

namespace {
std::wstring envVar(const wchar_t* name) {
  wchar_t buf[32768];
  const DWORD n = GetEnvironmentVariableW(name, buf, 32768);
  return n > 0 && n < 32768 ? std::wstring(buf, n) : std::wstring();
}
}  // namespace

std::filesystem::path configPath() {
  const std::wstring forced = envVar(L"EDIT_INI");
  if (!forced.empty()) return std::filesystem::path(forced);
  wchar_t exe[32768];
  const DWORD n = GetModuleFileNameW(nullptr, exe, 32768);
  if (n > 0 && n < 32768) {
    const std::filesystem::path beside = std::filesystem::path(std::wstring(exe, n)).parent_path() / L"edit.ini";
    std::error_code ec;
    if (std::filesystem::exists(beside, ec)) return beside;
  }
  const std::wstring appData = envVar(L"APPDATA");
  if (!appData.empty()) return std::filesystem::path(appData) / L"Edit" / L"edit.ini";
  return std::filesystem::path(L"edit.ini");
}

std::vector<std::u32string> driveRoots() {
  std::vector<std::u32string> out;
  const DWORD mask = GetLogicalDrives();
  for (int i = 0; i < 26; ++i) {
    if (mask & (1u << i)) out.push_back(std::u32string(1, static_cast<char32_t>(U'A' + i)) + U":\\");
  }
  return out;
}

}  // namespace plat
