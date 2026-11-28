#include "app/edit_app.h"

#include <cstdio>
#include <ctime>

#include "util/utf.h"

namespace fs = std::filesystem;

namespace {

std::u32string num(long long n) { return utf::u32(std::to_string(n)); }

std::vector<std::u32string> helpLines() {
  const char* text[] = {
      "Edit 0.1. Keys marked like ~this~; both modern and Borland keys work.",
      "",
      " ~File~",
      "   ~F2~  ~Ctrl+S~            Save",
      "   ~F12~  ~Ctrl+Shift+S~     Save as",
      "   ~F3~  ~Ctrl+O~            Open",
      "   ~Ctrl+N~                New file",
      "   ~Alt+X~                 Exit",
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
      "Edit 0.1 - a multi-window text editor for the terminal\n"
      "\n"
      "usage: edit [options] [file]\n"
      "\n"
      "  --theme=classic   Borland blue (the default)\n"
      "  --theme=dark      dark theme\n"
      "  --version         print the version\n"
      "  --help            this text\n"
      "\n"
      "Press F1 inside Edit for the keys.\n",
      stdout);
}

}  // namespace

int EditApp::run(const std::vector<std::wstring>& args) {
  fs::path file;
  for (const std::wstring& a : args) {
    if (a == L"--help" || a == L"-h" || a == L"/?" || a == L"-?") {
      printUsage();
      return 0;
    }
    if (a == L"--version") {
      std::fputs("Edit 0.1 (M1)\n", stdout);
      return 0;
    }
    if (a == L"--theme=dark" || a == L"--dark") {
      theme_ = &tv::darkTheme();
    } else if (a == L"--theme=classic") {
      theme_ = &tv::classicTheme();
    } else if (a.rfind(L"--", 0) == 0) {
      std::fprintf(stderr, "edit: unknown option %ls (try --help)\n", a.c_str());
      return 2;
    } else if (file.empty()) {
      file = a;
    }
  }

  std::u32string err;
  if (!con_.open(err)) {
    std::fprintf(stderr, "edit: %s\n", utf::toUtf8(err).c_str());
    return 2;
  }

  doc_ = std::make_unique<Document>();
  editor_ = std::make_unique<EditorView>(doc_.get(), theme_);
  editor_->onMessage = [this](const std::u32string& m, bool error) { showMessage(m, error); };
  layout();
  if (!file.empty()) openFile(file);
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
  editor_->bounds = {0, 1, w_, std::max(0, h_ - 2)};
  editor_->scrollToCursor();
}

void EditApp::showMessage(std::u32string m, bool error) {
  msg_ = std::move(m);
  msgError_ = error;
  msgTime_ = std::chrono::steady_clock::now();
}

void EditApp::drawAll() {
  screen_.resize(w_, h_);
  const tv::Theme& T = *theme_;
  if (w_ < 30 || h_ < 6) {
    screen_.fill({0, 0, w_, h_}, U' ', T.statusBar);
    screen_.text(0, 0, U"Window too small", T.statusBar);
    return;
  }

  // Top bar. M2 turns this into the menu bar.
  screen_.fill({0, 0, w_, 1}, U' ', T.menuBar);
  int x = screen_.hotText(1, 0, U"~≡~ ~Edit~  ", T.menuBar, T.menuBarHot) + 1;
  const std::u32string where = doc_->untitled() ? doc_->displayName() : doc_->path.u32string();
  std::time_t now = std::time(nullptr);
  std::tm tm{};
  localtime_s(&tm, &now);
  char clock[8];
  std::snprintf(clock, sizeof clock, "%02d:%02d", tm.tm_hour, tm.tm_min);
  screen_.text(w_ - 6, 0, utf::u32(clock), T.menuBar);
  screen_.text(x, 0, where, T.menuBar, w_ - x - 8);

  editor_->draw(screen_);
  drawStatus();
}

void EditApp::drawStatus() {
  const tv::Theme& T = *theme_;
  const int y = h_ - 1;
  screen_.fill({0, y, w_, 1}, U' ', T.statusBar);
  hints_.clear();

  // Right side: mode, line ending, encoding.
  const std::u32string right = std::u32string(editor_->overwrite() ? U"OVR" : U"INS") + U" │ " +
                               eolName(doc_->eol) + U" │ " + encodingName(doc_->encoding) + U" ";
  const int rx = std::max(0, w_ - static_cast<int>(right.size()));
  screen_.text(rx, y, right, T.statusBar);
  const int room = rx - 2;

  if (msg_.size() && std::chrono::steady_clock::now() - msgTime_ > std::chrono::seconds(6)) msg_.clear();

  if (prefix_ != Prefix::None) {
    const char32_t* text = prefix_ == Prefix::CtrlK
                               ? U" ~^K~  Block: ~B~egin ~K~=end ~C~opy ~V~=move ~Y~=delete ~H~ide ~I~/~U~ndent ~T~=word ~L~ine"
                               : U" ~^Q~  Quick: ~S~/~D~=line start/end ~R~/~C~=file ~E~/~X~=window ~B~/~K~=block ~Y~=del EOL";
    screen_.hotText(0, y, text, T.statusBar, T.statusHot, room);
  } else if (!msg_.empty()) {
    const tv::Attr a = msgError_ ? T.statusErr : T.statusBar;
    screen_.text(1, y, U" " + msg_ + U" ", a, room);
  } else {
    struct {
      const char32_t* label;
      Cmd cmd;
    } items[] = {
        {U"~F1~ Help", Cmd::Help},
        {U"~F2~ Save", Cmd::Save},
        {U"~F3~ Open", Cmd::Open},
        {U"~Ctrl+K~ Block", Cmd::None},
        {U"~Alt+X~ Exit", Cmd::Exit},
    };
    int x = 1;
    for (const auto& it : items) {
      const int w = tv::hotTextWidth(it.label);
      if (x + w > room) break;
      screen_.hotText(x, y, it.label, T.statusBar, T.statusHot);
      if (it.cmd != Cmd::None) hints_.push_back({x, x + w, it.cmd});
      x += w + 2;
    }
  }
}

void EditApp::present(tv::View* modal) {
  drawAll();
  if (modal) modal->draw(screen_);
  int cx = -1, cy = -1;
  bool block = false;
  const bool show = modal ? modal->cursor(cx, cy, block) : editor_->cursor(cx, cy, block);
  con_.present(screen_, show, cx, cy, block ? plat::CursorShape::Block : plat::CursorShape::Underline);
}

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
      editor_->pasteText(e.text);
      break;
    case tv::EventType::Mouse:
      if (e.mouse.kind == tv::MouseKind::Down && e.mouse.button == 1 && e.mouse.y == h_ - 1) {
        for (const Hint& h : hints_) {
          if (e.mouse.x >= h.x0 && e.mouse.x < h.x1) {
            command(h.cmd, false);
            return;
          }
        }
        return;
      }
      editor_->handleEvent(e);
      break;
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
    prefix_ = p;
    return;
  }
  bool extend = false;
  const Cmd c = keymap_.lookup(k, Prefix::None, extend);
  if (c != Cmd::None) {
    command(c, extend);
  } else if (k.ch) {
    editor_->typeChar(k.ch);
  }
}

void EditApp::command(Cmd c, bool extend) {
  switch (c) {
    case Cmd::New: cmdNew(); break;
    case Cmd::Open: cmdOpen(); break;
    case Cmd::Save: cmdSave(); break;
    case Cmd::SaveAs: cmdSaveAs(); break;
    case Cmd::Exit: cmdExit(); break;
    case Cmd::Help: cmdHelp(); break;
    case Cmd::GotoLine: cmdGotoLine(); break;
    default: editor_->exec(c, extend); break;
  }
}

// --- dialogs ---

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

// --- files ---

bool EditApp::confirmDiscard() {
  if (!doc_->modified()) return true;
  const int r = messageBox(U"Information", doc_->displayName() + U" has been modified. Save?",
                           {{U"~Y~es", tv::kYes}, {U"~N~o", tv::kNo}, {U"Cancel", tv::kCancel}}, tv::kCancel);
  if (r == tv::kYes) return cmdSave();
  return r == tv::kNo;
}

bool EditApp::openFile(const fs::path& p) {
  std::error_code ec;
  fs::path abs = fs::absolute(p, ec);
  if (ec) abs = p;
  auto d = std::make_unique<Document>();
  if (!fs::exists(abs, ec)) {
    d->path = abs;
    editor_->setDocument(d.get());
    doc_ = std::move(d);
    showMessage(U"New file: it will be created when you save");
    updateTitle();
    return true;
  }
  if (fs::is_directory(abs, ec)) {
    errorBox(abs.u32string() + U" is a folder, not a file.");
    return false;
  }
  std::u32string err;
  bool mixed = false;
  if (!d->load(abs, err, mixed)) {
    errorBox(err);
    return false;
  }
  editor_->setDocument(d.get());
  doc_ = std::move(d);
  std::u32string m = U"Read " + num(doc_->buf.lineCount()) + U" lines";
  if (doc_->encoding == Encoding::Ansi) m += U" (not UTF-8: read as Windows-1252, and saved the same way)";
  if (mixed) m += std::u32string(U" (mixed line endings: they'll all be saved as ") + eolName(doc_->eol) + U")";
  showMessage(m, false);
  updateTitle();
  return true;
}

bool EditApp::saveTo(const fs::path& p) {
  std::u32string err;
  bool fellBack = false;
  if (!doc_->save(p, err, fellBack)) {
    errorBox(err);
    return false;
  }
  if (fellBack) {
    showMessage(U"Saved as UTF-8: the text now has characters Windows-1252 can't hold");
  } else {
    showMessage(U"Saved " + doc_->displayName());
  }
  updateTitle();
  return true;
}

void EditApp::cmdNew() {
  if (!confirmDiscard()) return;
  auto d = std::make_unique<Document>();
  editor_->setDocument(d.get());
  doc_ = std::move(d);
  updateTitle();
}

void EditApp::cmdOpen() {
  if (!confirmDiscard()) return;
  std::u32string name;
  if (!doc_->untitled()) {
    name = doc_->path.parent_path().u32string();
    if (!name.empty() && name.back() != U'\\') name += U'\\';
  }
  if (!inputBox(U"Open a File", U"~N~ame", name) || name.empty()) return;
  openFile(fs::path(name));
}

bool EditApp::cmdSave() {
  if (doc_->untitled()) return cmdSaveAs();
  return saveTo(doc_->path);
}

bool EditApp::cmdSaveAs() {
  std::u32string name = doc_->untitled() ? std::u32string() : doc_->path.u32string();
  if (!inputBox(U"Save File As", U"~S~ave file as", name) || name.empty()) return false;
  std::error_code ec;
  fs::path p = fs::absolute(fs::path(name), ec);
  if (ec) p = fs::path(name);
  if (fs::is_directory(p, ec)) {
    errorBox(p.u32string() + U" is a folder. Type a file name.");
    return false;
  }
  if (fs::exists(p, ec) && (doc_->untitled() || !fs::equivalent(p, doc_->path, ec))) {
    const int r = messageBox(U"Warning", p.filename().u32string() + U" already exists. Overwrite it?",
                             {{U"~Y~es", tv::kYes}, {U"~N~o", tv::kNo}}, tv::kNo, /*focus*/ 1);
    if (r != tv::kYes) return false;
  }
  return saveTo(p);
}

void EditApp::cmdExit() {
  if (confirmDiscard()) quit_ = true;
}

void EditApp::cmdGotoLine() {
  std::u32string value;
  if (!inputBox(U"Go to Line Number", U"Enter new ~l~ine number (1-" + num(doc_->buf.lineCount()) + U")", value)) {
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
  editor_->gotoLine(static_cast<int>(n));
}

void EditApp::cmdHelp() {
  tv::TextViewer v(*theme_, U"Help", helpLines());
  execModal(v);
}

void EditApp::updateTitle() { con_.setTitle(doc_->displayName() + U" - Edit"); }
