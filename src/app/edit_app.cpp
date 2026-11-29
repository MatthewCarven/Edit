#include "app/edit_app.h"

#include <algorithm>
#include <cstdio>
#include <ctime>

#include "editor/syntax.h"
#include "tv/dialog.h"
#include "tv/file_dialog.h"
#include "tv/layout.h"
#include "util/utf.h"

namespace fs = std::filesystem;

namespace {

constexpr const char* kVersion = "Edit 0.3 (M3 part 1)";
constexpr int kRecentBase = 1000;  // menu command numbers for the recent files

std::u32string num(long long n) { return utf::u32(std::to_string(n)); }

std::vector<std::u32string> helpLines() {
  const char* text[] = {
      "Edit 0.2. Keys marked like ~this~; both modern and Borland keys work.",
      "",
      " ~Menus and windows~",
      "   ~F10~  ~Alt+F~ ~E~ ~S~ ~W~ ~O~ ~H~   The menus: File, Edit, Search, Window...",
      "   ~F6~  ~Shift+F6~          Next / previous window",
      "   ~Alt+1~ ... ~Alt+9~        Go to window 1-9; ~Alt+0~ lists them all",
      "   ~F5~                    Zoom the window / put it back",
      "   ~Ctrl+F5~               Move it with the arrows, resize with Shift",
      "   ~Alt+F3~  ~Ctrl+W~        Close the window",
      "   Mouse: drag a title to move a window, its bottom-right corner to",
      "   resize; double-click the title to zoom; [■] closes, [↑] zooms.",
      "",
      " ~File~",
      "   ~F2~  ~Ctrl+S~            Save",
      "   ~F12~  ~Ctrl+Shift+S~     Save as",
      "   ~F3~  ~Ctrl+O~            Open (in a new window)",
      "   ~Ctrl+N~                New file",
      "   ~Alt+X~                 Exit",
      "   File menu: the last nine files you opened",
      "",
      " ~Search~",
      "   ~Ctrl+F~  ~Ctrl+Q F~      Find: plain text or a regular expression",
      "   ~Ctrl+H~  ~Ctrl+Q A~      Replace (asks at each match, or Change all)",
      "   ~Ctrl+L~                Search again",
      "   ~Ctrl+K 0-9~            Set a bookmark; ~Ctrl+Q 0-9~ goes back to it",
      "   ~Ctrl+]~  ~Ctrl+Q [~      Jump to the matching bracket",
      "",
      " ~Moving~",
      "   ~Arrows~  ~Home~  ~End~  ~PgUp~  ~PgDn~",
      "   ~Ctrl+Left/Right~       Word left / right",
      "   ~Ctrl+Home/End~         Start / end of file",
      "   ~Ctrl+PgUp/PgDn~        Top / bottom of the window",
      "   ~Ctrl+Up/Down~          Scroll without moving the cursor",
      "   ~Ctrl+G~                Go to line",
      "   ~Ctrl+Q S/D~            Line start / end",
      "   ~Ctrl+Q R/C~            File start / end",
      "   ~Ctrl+Q E/X~            Window top / bottom",
      "",
      " ~Selecting~",
      "   ~Shift~ + any move key   Select as you move",
      "   Mouse: drag; double-click a word; triple-click a line",
      "   ~Ctrl+A~                Select all",
      "   ~Esc~                   Clear the selection",
      "",
      " ~Clipboard~ (the Windows clipboard, shared with other programs)",
      "   ~Ctrl+C~  ~Ctrl+Ins~      Copy",
      "   ~Ctrl+X~  ~Shift+Del~     Cut",
      "   ~Ctrl+V~  ~Shift+Ins~     Paste",
      "",
      " ~Editing~",
      "   ~Ins~                   Insert / overwrite",
      "   ~Tab~  ~Shift+Tab~        Indent / unindent (whole lines if the",
      "                         selection spans lines)",
      "   ~Ctrl+Backspace~        Delete word left",
      "   ~Ctrl+Del~  ~Ctrl+T~      Delete word right (or the selection)",
      "   ~Ctrl+Shift+Y~          Delete line",
      "   ~Ctrl+Q Y~              Delete to end of line",
      "   ~Ctrl+D~                Duplicate line (or the selection)",
      "   ~Alt+Up/Down~           Move line(s) up / down",
      "   ~Ctrl+Z~  ~Alt+Backspace~ Undo",
      "   ~Ctrl+Y~  ~Ctrl+Shift+Z~  Redo",
      "",
      " ~Borland blocks~ (stay marked while you move about)",
      "   ~Ctrl+K B~  ~Ctrl+K K~    Mark block begin / end",
      "   ~Ctrl+K T~  ~Ctrl+K L~    Mark word / line",
      "   ~Ctrl+K C~  ~Ctrl+K V~    Copy / move the block to the cursor",
      "   ~Ctrl+K Y~              Delete the block",
      "   ~Ctrl+K H~              Hide / show the block",
      "   ~Ctrl+K I~  ~Ctrl+K U~    Indent / unindent the block",
      "   ~Ctrl+Q B~  ~Ctrl+Q K~    Go to block begin / end",
      "   Copy and Cut also work on a marked block.",
      "",
      " ~Dialogs~",
      "   ~Tab~  ~Shift+Tab~        Next / previous field",
      "   ~Alt+letter~            Jump to the field or button with that letter",
      "   ~Enter~  ~Esc~            OK / Cancel",
      "   In the file dialog, Enter on a folder goes into it, and a pattern",
      "   such as *.txt in the name field filters the list.",
      "",
      " ~Settings~ (Options, theme, recent files) are kept in edit.ini, in",
      " %APPDATA%\\Edit. Its [keys] section changes keys, e.g. F3 = SearchAgain;",
      " the file lists every command name.",
      "",
      " ~Windows Terminal~ pastes by itself on Ctrl+V and Shift+Ins.",
      " Edit recognises that and inserts it as one paste (one Undo).",
      "",
      " ~Esc~ or ~F1~ closes this window.",
  };
  std::vector<std::u32string> out;
  for (const char* line : text) out.push_back(utf::u32(line));
  return out;
}

void printUsage() {
  std::fputs(
      "Edit 0.2 - a multi-window text editor for the terminal\n"
      "\n"
      "usage: edit [options] [file...]\n"
      "\n"
      "  --theme=classic   Borland blue (the default)\n"
      "  --theme=dark      dark theme\n"
      "  --config=FILE     use FILE for settings instead of edit.ini\n"
      "  --version         print the version\n"
      "  --help            this text\n"
      "\n"
      "Each file opens in its own window. Press F1 inside Edit for the keys.\n",
      stdout);
}

fs::path absolutePath(const fs::path& p) {
  std::error_code ec;
  fs::path a = fs::absolute(p, ec);
  return ec ? p : a.lexically_normal();
}

bool samePath(const fs::path& a, const fs::path& b) {
  std::error_code ec;
  if (fs::equivalent(a, b, ec)) return true;
  std::u32string x = a.lexically_normal().u32string(), y = b.lexically_normal().u32string();
  auto fold = [](std::u32string& s) {
    for (char32_t& c : s) {
      if (c >= U'A' && c <= U'Z') c += 32;
      if (c == U'/') c = U'\\';
    }
  };
  fold(x);
  fold(y);
  return x == y;
}

// A window nobody has touched: an empty NONAME file with no history.
bool pristine(const EditWindow* w) {
  const Document& d = *w->doc;
  return d.untitled() && !d.modified() && !d.canUndo() && d.buf.lineCount() == 1 && d.buf.lineLength(0) == 0;
}

int cmdId(Cmd c) { return static_cast<int>(c); }

// Ctrl+F5: arrows move the active window, Shift+arrows resize it.
class SizeMoveView : public tv::ModalView {
 public:
  SizeMoveView(Desktop& d, EditWindow* w) : desk_(d), win_(w), original_(w->view->bounds), zoomed_(w->view->zoomed) {
    win_->view->dragging = true;
  }
  ~SizeMoveView() override { win_->view->dragging = false; }

  void layout(int, int) override {}
  void draw(tv::ScreenBuffer&) override {}
  std::u32string statusHint() const override {
    return U" ~←↑↓→~ Move   ~Shift+←↑↓→~ Resize   ~Enter~ Done   ~Esc~ Put it back";
  }

  bool handleEvent(const tv::Event& e) override {
    if (e.type == tv::EventType::Mouse && e.mouse.kind == tv::MouseKind::Down) done = true;
    if (e.type != tv::EventType::Key) return true;
    const tv::KeyEvent& k = e.key;
    int dx = 0, dy = 0;
    switch (k.code) {
      case tv::kLeft: dx = -1; break;
      case tv::kRight: dx = 1; break;
      case tv::kUp: dy = -1; break;
      case tv::kDown: dy = 1; break;
      case tv::kEnter: done = true; return true;
      case tv::kEscape:
        win_->view->bounds = original_;
        win_->view->zoomed = zoomed_;
        win_->view->scrollToCursor();
        done = true;
        return true;
      default: return true;
    }
    tv::Rect b = win_->view->bounds;
    const tv::Rect a = desk_.area;
    if (k.mods & tv::ModShift) {
      b.w = std::clamp(b.w + dx, std::min(tv::kMinWinW, a.w), std::max(tv::kMinWinW, a.right() - b.x));
      b.h = std::clamp(b.h + dy, std::min(tv::kMinWinH, a.h), std::max(tv::kMinWinH, a.bottom() - b.y));
    } else {
      b.x += dx;
      b.y += dy;
      b = tv::clampMove(b, a);
    }
    desk_.setBounds(win_, b);
    return true;
  }

 private:
  Desktop& desk_;
  EditWindow* win_;
  tv::Rect original_;
  bool zoomed_;
};

}  // namespace

// --- start and main loop ---

int EditApp::run(const std::vector<std::wstring>& args) {
  std::vector<fs::path> files;
  bool themeFromArgs = false;
  for (const std::wstring& a : args) {
    if (a == L"--help" || a == L"-h" || a == L"/?" || a == L"-?") {
      printUsage();
      return 0;
    }
    if (a == L"--version") {
      std::printf("%s\n", kVersion);
      return 0;
    }
    if (a == L"--theme=dark" || a == L"--dark") {
      theme_ = &tv::darkTheme();
      themeFromArgs = true;
    } else if (a == L"--theme=classic") {
      theme_ = &tv::classicTheme();
      themeFromArgs = true;
    } else if (a.rfind(L"--config=", 0) == 0) {
      configPath_ = fs::path(a.substr(9));
    } else if (a.rfind(L"--", 0) == 0) {
      std::fprintf(stderr, "edit: unknown option %ls (try --help)\n", a.c_str());
      return 2;
    } else {
      files.emplace_back(a);
    }
  }

  std::u32string err;
  if (!con_.open(err)) {
    std::fprintf(stderr, "edit: %s\n", utf::toUtf8(err).c_str());
    return 2;
  }
  std::error_code ec;
  lastDir_ = fs::current_path(ec);

  buildMenus();
  layout();
  loadConfig(themeFromArgs);
  const std::u32string configNote = msg_;
  for (const fs::path& f : files) openFile(f);
  if (desk_.empty()) cmdNew();
  if (!configNote.empty()) showMessage(configNote, true);  // a problem in edit.ini outranks "Read 10 lines"
  updateTitle();

  while (!quit_) {
    present(nullptr);
    tv::Event e;
    if (con_.poll(e, 500)) handleEvent(e);
  }
  con_.close();
  return 0;
}

void EditApp::layout() {
  con_.size(w_, h_);
  w_ = std::max(w_, 1);
  h_ = std::max(h_, 1);
  desk_.setArea({0, 1, w_, std::max(0, h_ - 2)});
}

void EditApp::showMessage(std::u32string m, bool error) {
  msg_ = std::move(m);
  msgError_ = error;
  msgTime_ = std::chrono::steady_clock::now();
}

EditorView* EditApp::editor() const {
  EditWindow* w = desk_.active();
  return w ? w->view.get() : nullptr;
}

// --- drawing ---

void EditApp::drawAll(tv::ModalView* modal) {
  screen_.resize(w_, h_);
  const tv::Theme& T = *theme_;
  if (w_ < 30 || h_ < 8) {
    screen_.fill({0, 0, w_, h_}, U' ', T.statusBar);
    screen_.text(0, 0, U"Window too small", T.statusBar);
    return;
  }
  desk_.draw(screen_, T);
  menuBar_.draw(screen_, w_, T);
  if (modal) modal->draw(screen_);

  // The clock, top right, over whatever the menu bar drew.
  std::time_t now = std::time(nullptr);
  std::tm tm{};
  localtime_s(&tm, &now);
  char clock[8];
  std::snprintf(clock, sizeof clock, "%02d:%02d", tm.tm_hour, tm.tm_min);
  screen_.text(w_ - 6, 0, utf::u32(clock), T.menuBar);

  drawStatus(modal);
}

void EditApp::drawStatus(tv::ModalView* modal) {
  const tv::Theme& T = *theme_;
  const int y = h_ - 1;
  screen_.fill({0, y, w_, 1}, U' ', T.statusBar);
  hints_.clear();

  int room = w_ - 1;
  if (EditorView* ed = editor()) {
    const Document& d = ed->document();
    std::u32string right = std::u32string(ed->overwrite() ? U"OVR" : U"INS") + U" │ " + eolName(d.eol) + U" │ " +
                           encodingName(d.encoding) + U" ";
    if (const Language* lang = ed->syntax ? languageFor(d.path) : nullptr; lang && w_ >= 90) {
      right = std::u32string(languageName(lang)) + U" │ " + right;
    }
    const int rx = std::max(0, w_ - static_cast<int>(right.size()));
    screen_.text(rx, y, right, T.statusBar);
    room = rx - 2;
  }

  if (msg_.size() && std::chrono::steady_clock::now() - msgTime_ > std::chrono::seconds(6)) msg_.clear();

  if (modal) {
    screen_.hotText(0, y, modal->statusHint(), T.statusBar, T.statusHot, room);
    return;
  }
  if (prefix_ != Prefix::None) {
    const char32_t* text = prefix_ == Prefix::CtrlK
                               ? U" ~^K~  Block: ~B~egin ~K~=end ~C~opy ~V~=move ~Y~=delete ~H~ide ~I~/~U~ndent ~T~=word ~L~ine"
                               : U" ~^Q~  Quick: ~S~/~D~=line start/end ~R~/~C~=file ~E~/~X~=window ~B~/~K~=block ~Y~=del EOL";
    screen_.hotText(0, y, text, T.statusBar, T.statusHot, room);
    return;
  }
  if (!msg_.empty()) {
    const tv::Attr a = msgError_ ? T.statusErr : T.statusBar;
    screen_.text(1, y, U" " + msg_ + U" ", a, room);
    return;
  }

  struct Item {
    const char32_t* label;
    Cmd cmd;
  };
  static const Item withWindows[] = {
      {U"~F1~ Help", Cmd::Help},          {U"~F2~ Save", Cmd::Save},  {U"~F3~ Open", Cmd::Open},
      {U"~Alt+F3~ Close", Cmd::Close},    {U"~F6~ Next", Cmd::NextWindow}, {U"~F10~ Menu", Cmd::Menu},
      {U"~F5~ Zoom", Cmd::Zoom},          {U"~Alt+X~ Exit", Cmd::Exit},
  };
  static const Item noWindows[] = {
      {U"~F1~ Help", Cmd::Help}, {U"~F3~ Open", Cmd::Open}, {U"~Ctrl+N~ New", Cmd::New},
      {U"~F10~ Menu", Cmd::Menu}, {U"~Alt+X~ Exit", Cmd::Exit},
  };
  const Item* items = desk_.empty() ? noWindows : withWindows;
  const std::size_t n = desk_.empty() ? std::size(noWindows) : std::size(withWindows);
  int x = 1;
  for (std::size_t i = 0; i < n; ++i) {
    const int w = tv::hotTextWidth(items[i].label);
    if (x + w > room) break;
    screen_.hotText(x, y, items[i].label, T.statusBar, T.statusHot);
    hints_.push_back({x, x + w, items[i].cmd});
    x += w + 2;
  }
}

void EditApp::present(tv::ModalView* modal) {
  drawAll(modal);
  int cx = -1, cy = -1;
  bool block = false;
  bool show = false;
  if (modal) {
    show = modal->cursor(cx, cy, block);
  } else if (EditorView* ed = editor(); ed && !desk_.dragging()) {
    show = ed->cursor(cx, cy, block);
  }
  con_.present(screen_, show, cx, cy, block ? plat::CursorShape::Block : plat::CursorShape::Underline);
}

// --- input ---

void EditApp::handleEvent(const tv::Event& e) {
  switch (e.type) {
    case tv::EventType::Resize:
      layout();
      con_.invalidate();
      break;
    case tv::EventType::Key:
      handleKey(e.key);
      break;
    case tv::EventType::Paste:
      prefix_ = Prefix::None;
      msg_.clear();
      if (EditorView* ed = editor()) ed->pasteText(e.text);
      break;
    case tv::EventType::Mouse: {
      const tv::MouseEvent& m = e.mouse;
      if (m.kind == tv::MouseKind::Down && m.button == 1 && m.y == 0 && !desk_.dragging()) {
        const int t = menuBar_.titleAt(m.x);
        if (t >= 0) openMenu(t, true);
        return;
      }
      if (m.kind == tv::MouseKind::Down && m.button == 1 && m.y == h_ - 1 && !desk_.dragging()) {
        for (const Hint& h : hints_) {
          if (m.x >= h.x0 && m.x < h.x1) {
            command(h.cmd, false);
            return;
          }
        }
        return;
      }
      const Desktop::MouseResult r = desk_.mouse(m);
      if (r.close) closeWindow(r.close);
      if (m.kind == tv::MouseKind::Down) updateTitle();
      break;
    }
    default:
      break;
  }
}

void EditApp::handleKey(const tv::KeyEvent& k) {
  msg_.clear();
  if (prefix_ != Prefix::None) {
    const Prefix p = prefix_;
    prefix_ = Prefix::None;
    if (k.code == tv::kEscape) return;
    bool extend = false;
    const Cmd c = keymap_.lookup(k, p, extend);
    if (c == Cmd::None) {
      showMessage(std::u32string(p == Prefix::CtrlK ? U"^K" : U"^Q") + U" followed by that key does nothing");
    } else {
      command(c, false);
    }
    return;
  }
  Prefix p;
  if (keymap_.isPrefix(k, p)) {
    if (editor()) prefix_ = p;
    return;
  }
  // Alt+1..9: go to that window. Alt+letter: open that menu.
  if (k.mods == tv::ModAlt && k.code >= '1' && k.code <= '9') {
    if (EditWindow* w = desk_.byNumber(k.code - '0')) {
      desk_.activate(w);
      updateTitle();
    }
    return;
  }
  if (k.mods == tv::ModAlt) {
    const int m = menuBar_.menuForLetter(tv::letterOf(k));
    if (m >= 0) {
      openMenu(m, true);
      return;
    }
  }
  bool extend = false;
  const Cmd c = keymap_.lookup(k, Prefix::None, extend);
  if (c != Cmd::None) {
    command(c, extend);
  } else if (k.ch) {
    if (EditorView* ed = editor()) ed->typeChar(k.ch);
  }
}

void EditApp::command(Cmd c, bool extend) {
  EditWindow* w = desk_.active();
  switch (c) {
    case Cmd::New: cmdNew(); break;
    case Cmd::Open: cmdOpen(); break;
    case Cmd::Save: if (w) cmdSave(w); break;
    case Cmd::SaveAs: if (w) cmdSaveAs(w); break;
    case Cmd::SaveAll: cmdSaveAll(); break;
    case Cmd::Close: if (w) closeWindow(w); break;
    case Cmd::CloseAll: closeAll(); break;
    case Cmd::Exit: cmdExit(); break;
    case Cmd::Help: cmdHelp(); break;
    case Cmd::About: cmdAbout(); break;
    case Cmd::GotoLine: if (w) cmdGotoLine(); break;
    case Cmd::Zoom: if (w) desk_.zoom(w); break;
    case Cmd::NextWindow: desk_.next(); updateTitle(); break;
    case Cmd::PrevWindow: desk_.prev(); updateTitle(); break;
    case Cmd::Tile: desk_.tile(); break;
    case Cmd::Cascade: desk_.cascade(); break;
    case Cmd::SizeMove: if (w) sizeMove(); break;
    case Cmd::WindowList: if (w) windowList(); break;
    case Cmd::Menu: openMenu(0, false); break;
    case Cmd::OptionsEditor: optionsEditor(); break;
    case Cmd::OptionsColors: optionsColors(); break;
    case Cmd::Find: if (w) cmdFind(); break;
    case Cmd::Replace: if (w) cmdReplace(); break;
    case Cmd::SearchAgain: if (w) cmdSearchAgain(); break;
    default:
      if (EditorView* ed = editor()) ed->exec(c, extend);
      break;
  }
}

// --- menus ---

void EditApp::buildMenus() {
  using tv::Menu;
  using tv::MenuItem;
  auto item = [](const char32_t* label, const char32_t* key, Cmd c, const char32_t* help) {
    return MenuItem{label, key, cmdId(c), help, true};
  };
  const MenuItem sep{};
  menuBar_.menus = {
      Menu{U"~F~ile",
           {item(U"~N~ew", U"Ctrl+N", Cmd::New, U"Start a new file in a new window"),
            item(U"~O~pen...", U"F3", Cmd::Open, U"Open a file in a new window"),
            item(U"~S~ave", U"F2", Cmd::Save, U"Save the file in the active window"),
            item(U"Save ~a~s...", U"F12", Cmd::SaveAs, U"Save the active file under a new name"),
            item(U"Save a~l~l", U"", Cmd::SaveAll, U"Save every modified file"), sep,
            item(U"~C~lose", U"Alt+F3", Cmd::Close, U"Close the active window")}},
      Menu{U"~E~dit",
           {item(U"~U~ndo", U"Ctrl+Z", Cmd::Undo, U"Undo the last change"),
            item(U"~R~edo", U"Ctrl+Y", Cmd::Redo, U"Redo what Undo took back"), sep,
            item(U"Cu~t~", U"Ctrl+X", Cmd::Cut, U"Move the selection to the clipboard"),
            item(U"~C~opy", U"Ctrl+C", Cmd::Copy, U"Copy the selection to the clipboard"),
            item(U"~P~aste", U"Ctrl+V", Cmd::Paste, U"Insert the clipboard's text"),
            item(U"C~l~ear", U"Del", Cmd::Delete, U"Delete the selection"), sep,
            item(U"Select ~a~ll", U"Ctrl+A", Cmd::SelectAll, U"Select the whole file"),
            item(U"~D~uplicate line", U"Ctrl+D", Cmd::DuplicateLine, U"Copy the line (or selection) below itself")}},
      Menu{U"~S~earch",
           {item(U"~F~ind...", U"Ctrl+F", Cmd::Find, U"Find text, plain or a regular expression"),
            item(U"~R~eplace...", U"Ctrl+H", Cmd::Replace, U"Find text and replace it"),
            item(U"~S~earch again", U"Ctrl+L", Cmd::SearchAgain, U"Repeat the last Find or Replace"), sep,
            item(U"~G~o to line number...", U"Ctrl+G", Cmd::GotoLine, U"Move the cursor to a line")}},
      Menu{U"~W~indow",
           {item(U"~T~ile", U"", Cmd::Tile, U"Arrange the windows side by side"),
            item(U"C~a~scade", U"", Cmd::Cascade, U"Stack the windows, each title showing"),
            item(U"Close a~l~l", U"", Cmd::CloseAll, U"Close every window"), sep,
            item(U"~S~ize/Move", U"Ctrl+F5", Cmd::SizeMove, U"Move or resize the window with the keys"),
            item(U"~Z~oom", U"F5", Cmd::Zoom, U"Enlarge the window to the whole desktop, or put it back"),
            item(U"~N~ext", U"F6", Cmd::NextWindow, U"Go to the next window"),
            item(U"~P~revious", U"Shift+F6", Cmd::PrevWindow, U"Go to the previous window"),
            item(U"~C~lose", U"Alt+F3", Cmd::Close, U"Close the active window"), sep,
            item(U"~L~ist...", U"Alt+0", Cmd::WindowList, U"Choose a window from a list")}},
      Menu{U"~O~ptions",
           {item(U"~E~ditor...", U"", Cmd::OptionsEditor, U"Tab size, tab characters, auto indent"),
            item(U"~C~olors...", U"", Cmd::OptionsColors, U"Classic Borland blue or dark")}},
      Menu{U"~H~elp",
           {item(U"~K~eys", U"F1", Cmd::Help, U"Every key Edit knows"),
            item(U"~A~bout...", U"", Cmd::About, U"Which Edit this is")}},
  };
}

std::vector<tv::MenuItem> EditApp::fileMenuItems() const {
  // The fixed items, then the recent files, then Exit.
  std::vector<tv::MenuItem> items = menuBar_.menus[0].items;
  while (!items.empty() && (items.back().label.empty() || items.back().command >= kRecentBase ||
                            items.back().command == static_cast<int>(Cmd::Exit))) {
    items.pop_back();
  }
  if (!config_.recent.empty()) items.push_back({});
  for (std::size_t i = 0; i < config_.recent.size(); ++i) {
    const fs::path& f = config_.recent[i];
    tv::MenuItem it;
    it.label = U"~" + num(static_cast<long long>(i) + 1) + U"~ " + f.filename().u32string();
    it.key = tv::shortenPath(f.parent_path().u32string(), 28);
    it.command = kRecentBase + static_cast<int>(i);
    it.help = U"Open " + f.u32string();
    items.push_back(it);
  }
  items.push_back({});
  items.push_back({U"E~x~it", U"Alt+X", cmdId(Cmd::Exit), U"Leave Edit (it asks about unsaved files)", true});
  return items;
}

void EditApp::updateMenus() {
  menuBar_.menus[0].items = fileMenuItems();
  EditorView* ed = editor();
  bool anyModified = false;
  for (const auto& w : desk_.wins) anyModified |= w->doc->modified();
  for (auto& m : menuBar_.menus) {
    for (auto& it : m.items) {
      if (it.label.empty()) continue;
      switch (static_cast<Cmd>(it.command)) {
        case Cmd::Save:
        case Cmd::SaveAs:
        case Cmd::Close:
        case Cmd::GotoLine:
        case Cmd::Zoom:
        case Cmd::SizeMove:
        case Cmd::SelectAll:
        case Cmd::DuplicateLine:
        case Cmd::Tile:
        case Cmd::Cascade:
        case Cmd::CloseAll:
        case Cmd::WindowList: it.enabled = ed != nullptr; break;
        case Cmd::SaveAll: it.enabled = anyModified; break;
        case Cmd::NextWindow:
        case Cmd::PrevWindow: it.enabled = desk_.wins.size() > 1; break;
        case Cmd::Undo: it.enabled = ed && ed->document().canUndo(); break;
        case Cmd::Redo: it.enabled = ed && ed->document().canRedo(); break;
        case Cmd::Cut:
        case Cmd::Copy: it.enabled = ed && ed->canCopy(); break;
        case Cmd::Paste: it.enabled = ed && plat::clipboardHasText(); break;
        case Cmd::Delete: it.enabled = ed && ed->hasSelection(); break;
        case Cmd::Find:
        case Cmd::Replace: it.enabled = ed != nullptr; break;
        case Cmd::SearchAgain: it.enabled = ed && lastSearch_ != LastSearch::None; break;
        default: it.enabled = true; break;
      }
    }
  }
}

void EditApp::openMenu(int menu, bool dropped) {
  updateMenus();
  tv::MenuView v(menuBar_, *theme_, menu, dropped);
  execModal(v);
  if (v.command >= kRecentBase) {
    const std::size_t i = static_cast<std::size_t>(v.command - kRecentBase);
    if (i < config_.recent.size()) {
      const fs::path f = config_.recent[i];
      openFile(f);
    }
  } else if (v.command) {
    command(static_cast<Cmd>(v.command), false);
  } else if (v.forward.type == tv::EventType::Key) {
    handleKey(v.forward.key);
  }
}

// --- modal dialogs ---

int EditApp::execModal(tv::ModalView& v) {
  prefix_ = Prefix::None;
  v.done = false;
  while (!v.done) {
    v.layout(w_, h_);
    present(&v);
    tv::Event e;
    if (!con_.poll(e, 500)) continue;
    if (e.type == tv::EventType::Resize) {
      layout();
      con_.invalidate();
      continue;
    }
    v.handleEvent(e);
  }
  return v.result;
}

int EditApp::messageBox(std::u32string title, std::u32string text, std::vector<tv::ButtonSpec> buttons,
                        int cancelResult, int focus) {
  tv::MessageDialog d(*theme_, std::move(title), std::move(text), std::move(buttons), cancelResult, focus);
  return execModal(d);
}

void EditApp::errorBox(std::u32string text) { messageBox(U"Error", std::move(text), {{U"O~K~", tv::kOk}}, tv::kOk); }

bool EditApp::inputBox(std::u32string title, std::u32string label, std::u32string& value) {
  tv::InputDialog d(*theme_, std::move(title), std::move(label), value);
  if (execModal(d) != tv::kOk) return false;
  value = d.value();
  return true;
}

// --- windows ---

EditWindow* EditApp::newWindow(std::unique_ptr<Document> doc) {
  EditWindow* w = desk_.add(std::move(doc), theme_);
  applySettings(*w->view);
  w->view->onMessage = [this](const std::u32string& m, bool error) { showMessage(m, error); };
  updateTitle();
  return w;
}

int EditApp::nextUntitledNumber() const {
  for (int n = 0;; ++n) {
    bool used = false;
    for (const auto& w : desk_.wins) used |= w->doc->untitled() && w->doc->untitledNumber == n;
    if (!used) return n;
  }
}

bool EditApp::confirmClose(EditWindow* w) {
  if (!w->doc->modified()) return true;
  desk_.activate(w);
  updateTitle();
  const int r = messageBox(U"Information", w->doc->displayName() + U" has been modified. Save?",
                           {{U"~Y~es", tv::kYes}, {U"~N~o", tv::kNo}, {U"Cancel", tv::kCancel}}, tv::kCancel);
  if (r == tv::kYes) return cmdSave(w);
  return r == tv::kNo;
}

bool EditApp::closeWindow(EditWindow* w) {
  if (!confirmClose(w)) return false;
  desk_.remove(w);
  updateTitle();
  return true;
}

bool EditApp::closeAll() {
  while (EditWindow* w = desk_.active()) {
    if (!closeWindow(w)) return false;
  }
  return true;
}

void EditApp::sizeMove() {
  SizeMoveView v(desk_, desk_.active());
  execModal(v);
}

void EditApp::windowList() {
  tv::Dialog d(*theme_, U"Window List", 60, 16);
  auto* list = d.add<tv::ListBox>(tv::Rect{3, 3, 40, 10});
  d.add<tv::Label>(tv::Rect{3, 2, 12, 1}, U"~W~indows", list);
  d.add<tv::Button>(46, 3, U"O~K~", tv::kOk, true);
  d.add<tv::Button>(46, 6, U"Cancel", tv::kCancel);
  list->hint = U" ~↑↓~ Choose   ~Enter~ Go to that window   ~Esc~ Cancel";

  std::vector<EditWindow*> order;  // front to back
  std::vector<std::u32string> items;
  for (auto it = desk_.wins.rbegin(); it != desk_.wins.rend(); ++it) {
    EditWindow* w = it->get();
    order.push_back(w);
    const int n = w->view->windowNumber;
    std::u32string s = n ? num(n) + U"  " : U"   ";
    s += w->doc->untitled() ? w->doc->displayName() : w->doc->path.u32string();
    if (w->doc->modified()) s += U" *";
    items.push_back(s);
  }
  list->setItems(std::move(items));
  list->onActivate = [&d] { d.close(tv::kOk); };
  if (execModal(d) == tv::kOk && list->cur() < static_cast<int>(order.size())) {
    desk_.activate(order[static_cast<std::size_t>(list->cur())]);
    updateTitle();
  }
}

// --- files ---

fs::path EditApp::browseDir() const {
  if (EditWindow* w = desk_.active(); w && !w->doc->untitled()) return w->doc->path.parent_path();
  return lastDir_;
}

bool EditApp::openFile(const fs::path& p) {
  const fs::path abs = absolutePath(p);
  for (const auto& w : desk_.wins) {
    if (!w->doc->untitled() && samePath(w->doc->path, abs)) {
      desk_.activate(w.get());
      updateTitle();
      return true;
    }
  }

  auto d = std::make_unique<Document>();
  std::error_code ec;
  std::u32string message;
  if (!fs::exists(abs, ec)) {
    d->path = abs;
    message = U"New file: it will be created when you save";
  } else if (fs::is_directory(abs, ec)) {
    errorBox(abs.u32string() + U" is a folder, not a file.");
    return false;
  } else {
    std::u32string err;
    bool mixed = false;
    if (!d->load(abs, err, mixed)) {
      errorBox(err);
      return false;
    }
    message = U"Read " + num(d->buf.lineCount()) + U" lines";
    if (d->encoding == Encoding::Ansi) message += U" (not UTF-8: read as Windows-1252, and saved the same way)";
    if (mixed) message += std::u32string(U" (mixed line endings: they'll all be saved as ") + eolName(d->eol) + U")";
  }

  // An untouched NONAME window gives way to the file, as in Turbo C++.
  EditWindow* old = desk_.active();
  if (old && pristine(old)) {
    const tv::Rect bounds = old->view->bounds, restore = old->restore;
    const bool zoomed = old->view->zoomed;
    desk_.remove(old);
    EditWindow* w = newWindow(std::move(d));
    w->view->bounds = bounds;
    w->view->zoomed = zoomed;
    w->restore = restore;
  } else {
    newWindow(std::move(d));
  }
  noteRecent(abs);
  showMessage(message);
  updateTitle();
  return true;
}

bool EditApp::saveTo(EditWindow* w, const fs::path& p) {
  std::u32string err;
  bool fellBack = false;
  if (!w->doc->save(p, err, fellBack)) {
    errorBox(err);
    return false;
  }
  noteRecent(p);
  if (fellBack) {
    showMessage(U"Saved as UTF-8: the text now has characters Windows-1252 can't hold");
  } else {
    showMessage(U"Saved " + w->doc->displayName());
  }
  updateTitle();
  return true;
}

void EditApp::cmdNew() {
  auto d = std::make_unique<Document>();
  d->untitledNumber = nextUntitledNumber();
  newWindow(std::move(d));
}

void EditApp::cmdOpen() {
  tv::FileDialog d(*theme_, tv::FileDialog::Mode::Open, browseDir(), U"");
  if (execModal(d) != tv::kOk) return;
  lastDir_ = d.chosen.parent_path();
  openFile(d.chosen);
}

bool EditApp::cmdSave(EditWindow* w) {
  if (w->doc->untitled()) return cmdSaveAs(w);
  return saveTo(w, w->doc->path);
}

bool EditApp::cmdSaveAs(EditWindow* w) {
  desk_.activate(w);
  const std::u32string name = w->doc->untitled() ? std::u32string() : w->doc->path.filename().u32string();
  tv::FileDialog d(*theme_, tv::FileDialog::Mode::Save, browseDir(), name);
  if (execModal(d) != tv::kOk) return false;
  const fs::path p = d.chosen;
  lastDir_ = p.parent_path();
  std::error_code ec;
  for (const auto& other : desk_.wins) {
    if (other.get() != w && !other->doc->untitled() && samePath(other->doc->path, p)) {
      errorBox(p.filename().u32string() + U" is open in another window. Close that one first.");
      return false;
    }
  }
  if (fs::exists(p, ec) && (w->doc->untitled() || !samePath(p, w->doc->path))) {
    const int r = messageBox(U"Warning", p.filename().u32string() + U" already exists. Overwrite it?",
                             {{U"~Y~es", tv::kYes}, {U"~N~o", tv::kNo}}, tv::kNo, /*focus*/ 1);
    if (r != tv::kYes) return false;
  }
  return saveTo(w, p);
}

void EditApp::cmdSaveAll() {
  int saved = 0;
  std::vector<EditWindow*> todo;
  for (const auto& w : desk_.wins) {
    if (w->doc->modified()) todo.push_back(w.get());
  }
  for (EditWindow* w : todo) {
    if (!cmdSave(w)) return;  // cancelled or failed: stop there
    ++saved;
  }
  showMessage(saved == 0 ? U"Nothing needed saving" : U"Saved " + num(saved) + (saved == 1 ? U" file" : U" files"));
}

void EditApp::cmdExit() {
  // Ask about each modified file, front window first; Cancel anywhere stays.
  std::vector<EditWindow*> order;
  for (auto it = desk_.wins.rbegin(); it != desk_.wins.rend(); ++it) order.push_back(it->get());
  for (EditWindow* w : order) {
    if (!confirmClose(w)) return;
  }
  quit_ = true;
}

// --- the rest ---

void EditApp::cmdGotoLine() {
  EditorView* ed = editor();
  std::u32string value;
  if (!inputBox(U"Go to Line Number",
                U"Enter new ~l~ine number (1-" + num(ed->document().buf.lineCount()) + U")", value)) {
    return;
  }
  long long n = 0;
  bool any = false;
  for (char32_t c : value) {
    if (c >= U'0' && c <= U'9') {
      n = n * 10 + (c - U'0');
      any = true;
      if (n > 100000000) break;
    } else if (c != U' ') {
      any = false;
      break;
    }
  }
  if (!any) {
    showMessage(U"That isn't a line number", true);
    return;
  }
  ed->gotoLine(static_cast<int>(n));
}

void EditApp::cmdHelp() {
  tv::TextViewer v(*theme_, U"Help", helpLines());
  execModal(v);
}

void EditApp::cmdAbout() {
  messageBox(U"About", utf::u32(kVersion) +
                           U"\n\nA multi-window text editor for the terminal, in the spirit of Borland's Turbo C++ "
                           U"for DOS.",
             {{U"O~K~", tv::kOk}}, tv::kOk);
}

void EditApp::optionsEditor() {
  tv::Dialog d(*theme_, U"Editor Options", 50, 14);
  auto* tab = d.add<tv::InputField>(tv::Rect{16, 2, 6, 1}, num(config_.tabSize));
  d.add<tv::Label>(tv::Rect{3, 2, 12, 1}, U"~T~ab size", tab);
  auto* boxes = d.add<tv::CheckBoxes>(
      tv::Rect{3, 4, 30, 3},
      std::vector<std::u32string>{U"~U~se tab characters", U"~A~uto indent", U"~S~yntax colouring"});
  boxes->values = {config_.useTabs, config_.autoIndent, config_.syntax};
  d.add<tv::StaticText>(tv::Rect{3, 8, 44, 1}, U"Applies to every window.");
  d.add<tv::Button>(24, 10, U"O~K~", tv::kOk, true);
  d.add<tv::Button>(36, 10, U"Cancel", tv::kCancel);
  tab->hint = U" Columns per tab stop, 1 to 16   ~Tab~ Next field   ~Enter~ OK   ~Esc~ Cancel";
  boxes->hint = U" ~Space~ Tick or untick   ~↑↓~ Move   ~Enter~ OK   ~Esc~ Cancel";
  if (execModal(d) != tv::kOk) return;

  int n = 0;
  for (char32_t c : tab->text()) {
    if (c >= U'0' && c <= U'9' && n < 1000) n = n * 10 + static_cast<int>(c - U'0');
  }
  if (n < 1 || n > 16) {
    showMessage(U"Tab size must be 1 to 16; it stays at " + num(config_.tabSize), true);
  } else {
    config_.tabSize = n;
  }
  config_.useTabs = boxes->values[0];
  config_.autoIndent = boxes->values[1];
  config_.syntax = boxes->values[2];
  for (const auto& w : desk_.wins) applySettings(*w->view);
  saveConfig();
}

void EditApp::optionsColors() {
  tv::Dialog d(*theme_, U"Colors", 44, 10);
  auto* radio = d.add<tv::RadioButtons>(tv::Rect{3, 3, 36, 2},
                                        std::vector<std::u32string>{U"~C~lassic Borland blue", U"~D~ark"},
                                        theme_ == &tv::darkTheme() ? 1 : 0);
  d.add<tv::Label>(tv::Rect{3, 2, 10, 1}, U"~T~heme", radio);
  d.add<tv::Button>(18, 6, U"O~K~", tv::kOk, true);
  d.add<tv::Button>(30, 6, U"Cancel", tv::kCancel);
  radio->hint = U" ~↑↓~ Choose a theme   ~Enter~ OK   ~Esc~ Cancel";
  if (execModal(d) != tv::kOk) return;
  applyTheme(radio->value == 1 ? &tv::darkTheme() : &tv::classicTheme());
  config_.theme = radio->value == 1 ? U"dark" : U"classic";
  saveConfig();
}

void EditApp::applyTheme(const tv::Theme* t) {
  theme_ = t;
  for (const auto& w : desk_.wins) w->view->setTheme(t);
}

void EditApp::loadConfig(bool themeFromArgs) {
  if (configPath_.empty()) configPath_ = plat::configPath();
  std::u32string err;
  std::vector<std::u32string> warnings;
  if (!config_.load(configPath_, err, warnings)) warnings.push_back(err);
  if (!themeFromArgs) theme_ = config_.theme == U"dark" ? &tv::darkTheme() : &tv::classicTheme();
  for (const auto& [key, cmd] : config_.keys) {
    std::u32string why;
    if (!keymap_.rebind(key, cmd, why)) warnings.push_back(key + U" = " + cmd + U": " + why);
  }
  if (!warnings.empty()) {
    showMessage(U"edit.ini: " + warnings.front() + (warnings.size() > 1 ? U" (and more)" : U""), true);
  }
}

void EditApp::saveConfig() {
  std::u32string err;
  if (config_.save(configPath_, err)) {
    configSaveFailed_ = false;
  } else if (!configSaveFailed_) {
    configSaveFailed_ = true;
    showMessage(err + U": settings won't be kept", true);
  }
}

void EditApp::noteRecent(const fs::path& p) {
  config_.addRecent(p);
  saveConfig();
}

void EditApp::applySettings(EditorView& v) const {
  v.tabSize = config_.tabSize;
  v.useTabs = config_.useTabs;
  v.autoIndent = config_.autoIndent;
  v.syntax = config_.syntax;
}

void EditApp::updateTitle() {
  EditWindow* w = desk_.active();
  con_.setTitle(w ? w->doc->displayName() + U" - Edit" : U"Edit");
}
