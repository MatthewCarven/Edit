#include <string>
#include <vector>

#include "app/edit_app.h"

int wmain(int argc, wchar_t** argv) {
  std::vector<std::wstring> args(argv + 1, argv + argc);
  EditApp app;
  return app.run(args);
}
