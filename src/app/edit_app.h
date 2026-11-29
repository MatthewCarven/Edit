#pragma once
// The application: owns the console, the desktop of edit windows, the menu
// bar and the status line; turns keys, menus and clicks into commands; runs
// the file and window commands and their dialogs.

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "app/config.h"
#include "app/desktop.h"
#include "app/keymap.h"
#include "editor/search.h"
#include "platform/console.h"
#include "tv/dialogs.h"
#include "tv/menu.h"
#include "tv/screen.h"
#include "tv/theme.h"

class EditApp {
 public:
  int run(const std::vector<std::wstring>& args);

 private:
  struct Hint {
    int x0, x1;
    Cmd cmd;
  };

  // Screen.
  void layout();
  void drawAll(tv::ModalView* modal);
  void drawStatus(tv::ModalView* modal);
  void present(tv::ModalView* modal);
  void showMessage(std::u32string m, bool error = false);

  // Input. waitEvent is poll() plus the console closing, which never returns.
  bool waitEvent(tv::Event& e, int timeoutMs);
  void handleEvent(const tv::Event& e);
  void handleKey(const tv::KeyEvent& k);
  void command(Cmd c, bool extend);

  // Menus.
  void buildMenus();
  void updateMenus();
  void openMenu(int menu, bool dropped);

  // Modal dialogs.
  int execModal(tv::ModalView& v);
  int messageBox(std::u32string title, std::u32string text, std::vector<tv::ButtonSpec> buttons, int cancelResult,
                 int focus = 0);
  void errorBox(std::u32string text);
  bool inputBox(std::u32string title, std::u32string label, std::u32string& value);

  // Windows.
  EditorView* editor() const;
  EditWindow* newWindow(std::shared_ptr<Document> doc);
  // Offers to save; false if cancelled. A file another window still shows
  // isn't asked about unless `evenIfShared` (on exit).
  bool confirmClose(EditWindow* w, bool evenIfShared = false);
  bool closeWindow(EditWindow* w);
  void cmdNewView();
  void cmdShowClipboard();
  EditWindow* clipboardWindow() const;
  void refreshClipboardWindow(bool force);  // if the clipboard changed
  bool closeAll();
  void sizeMove();
  void windowList();

  // Files. openFile returns the file's window, or nullptr; `remember` adds
  // it to the recent files.
  EditWindow* openFile(const std::filesystem::path& p, bool remember = true);
  bool saveTo(EditWindow* w, const std::filesystem::path& p);
  void cmdNew();
  void cmdOpen();
  bool cmdSave(EditWindow* w);
  bool cmdSaveAs(EditWindow* w);
  void cmdSaveAll();
  void cmdExit();
  std::filesystem::path browseDir() const;

  // Find and Replace (search_cmds.cpp).
  void cmdFind();
  void cmdReplace();
  void cmdSearchAgain();
  int searchDialog(bool replace);
  bool findNext(bool first);
  void replaceRun(bool all, bool first);
  void searchScope(const TextBuffer& b, Pos& lo, Pos& hi) const;

  // The rest.
  void cmdGotoLine();
  void cmdHelp();
  void cmdAbout();
  void optionsEditor();
  void optionsColors();
  void applyTheme(const tv::Theme* t);
  void applySettings(EditorView& v) const;
  void loadConfig(bool themeFromArgs);
  void saveConfig();
  void noteRecent(const std::filesystem::path& p);

  // The last session and recovery files (the console closed with unsaved work).
  void saveSession();
  void restoreSession();
  [[noreturn]] void onConsoleClose();
  std::filesystem::path recoveryFileFor(const Document& d) const;
  int askRecovery(const std::filesystem::path& file, const std::filesystem::path& rec);
  void recoverUntitled();
  std::vector<tv::MenuItem> fileMenuItems() const;
  void updateTitle();
  int nextUntitledNumber() const;

  plat::Console con_;
  tv::ScreenBuffer screen_;
  const tv::Theme* theme_ = &tv::classicTheme();
  Keymap keymap_;
  Desktop desk_;
  tv::MenuBar menuBar_;
  Config config_;
  std::filesystem::path configPath_;
  bool configSaveFailed_ = false;  // say so once, not on every save
  std::filesystem::path lastDir_;  // where the last file dialog left off
  Prefix prefix_ = Prefix::None;
  std::u32string msg_;
  bool msgError_ = false;
  std::chrono::steady_clock::time_point msgTime_{};
  std::vector<Hint> hints_;

  // The last search, for Search again and to fill in the dialogs.
  enum class LastSearch { None, Find, Replace };
  Searcher searcher_;
  std::u32string findText_, replaceText_;
  SearchOptions searchOpt_;
  bool backward_ = false, selectedScope_ = false, entireOrigin_ = false, promptReplace_ = true;
  Pos scopeLo_{}, scopeHi_{};
  LastSearch lastSearch_ = LastSearch::None;

  std::uint32_t clipSeq_ = 0;  // the clipboard the clipboard window shows

  bool quit_ = false;
  int w_ = 80, h_ = 25;
};
