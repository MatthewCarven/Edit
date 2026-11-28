#pragma once
// The application: owns the console, the document and its window, turns keys
// into commands, and runs the file commands and their dialogs.

#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "app/keymap.h"
#include "editor/document.h"
#include "editor/editor_view.h"
#include "platform/console.h"
#include "tv/dialogs.h"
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

  void layout();
  void drawAll();
  void drawStatus();
  void present(tv::View* modal);
  void handleEvent(const tv::Event& e);
  void handleKey(const tv::KeyEvent& k);
  void command(Cmd c, bool extend);
  void showMessage(std::u32string m, bool error = false);

  int execModal(tv::ModalView& v);
  int messageBox(std::u32string title, std::u32string text, std::vector<tv::ButtonSpec> buttons, int cancelResult,
                 int focus = 0);
  void errorBox(std::u32string text);
  bool inputBox(std::u32string title, std::u32string label, std::u32string& value);

  bool confirmDiscard();
  bool openFile(const std::filesystem::path& p);
  bool saveTo(const std::filesystem::path& p);
  void cmdNew();
  void cmdOpen();
  bool cmdSave();
  bool cmdSaveAs();
  void cmdExit();
  void cmdGotoLine();
  void cmdHelp();
  void updateTitle();

  plat::Console con_;
  tv::ScreenBuffer screen_;
  const tv::Theme* theme_ = &tv::classicTheme();
  Keymap keymap_;
  std::unique_ptr<Document> doc_;
  std::unique_ptr<EditorView> editor_;
  Prefix prefix_ = Prefix::None;
  std::u32string msg_;
  bool msgError_ = false;
  std::chrono::steady_clock::time_point msgTime_{};
  std::vector<Hint> hints_;
  bool quit_ = false;
  int w_ = 80, h_ = 25;
};
