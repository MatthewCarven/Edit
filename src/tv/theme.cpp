#include "tv/theme.h"

namespace tv {
namespace {

// The 16 colours of the EGA/VGA text palette, as Borland's IDEs showed them.
namespace ega {
constexpr std::uint32_t black = 0x000000, blue = 0x0000AA, green = 0x00AA00, cyan = 0x00AAAA,
                        red = 0xAA0000, magenta = 0xAA00AA, brown = 0xAA5500, lightGray = 0xAAAAAA,
                        darkGray = 0x555555, lightBlue = 0x5555FF, lightGreen = 0x55FF55,
                        lightCyan = 0x55FFFF, lightRed = 0xFF5555, lightMagenta = 0xFF55FF,
                        yellow = 0xFFFF55, white = 0xFFFFFF;
}

const Theme kClassic = [] {
  using namespace ega;
  Theme t{};
  t.name = U"Classic";
  t.desktopChar = U'░';
  t.desktop = {blue, lightGray};
  t.menuBar = {black, lightGray};
  t.menuBarHot = {red, lightGray};
  t.menuSel = {black, green};
  t.menuSelHot = {red, green};
  t.menuDisabled = {darkGray, lightGray};
  t.menuSelDisabled = {darkGray, green};
  t.statusBar = {black, lightGray};
  t.statusHot = {red, lightGray};
  t.statusErr = {white, red};
  t.frameActive = {white, blue};
  t.framePassive = {lightGray, blue};
  t.frameIcon = {lightGreen, blue};
  t.title = {white, blue};
  t.frameDrag = {lightGreen, blue};
  t.text = {yellow, blue};
  t.selected = {black, cyan};
  // Borland C++ 3.1's editor colours.
  t.synKeyword = {white, blue};
  t.synType = {white, blue};
  t.synComment = {lightGray, blue};
  t.synString = {lightCyan, blue};
  t.synNumber = {lightCyan, blue};
  t.synPreproc = {lightGreen, blue};
  t.bracket = {white, darkGray};
  t.scrollBar = {blue, cyan};
  t.scrollThumb = {blue, cyan};
  t.dlgFrame = {white, lightGray};
  t.dlgTitle = {white, lightGray};
  t.dlgText = {black, lightGray};
  t.dlgHot = {yellow, lightGray};
  t.dlgIcon = {lightGreen, lightGray};
  t.input = {white, blue};
  t.inputSel = {white, green};
  t.inputArrow = {lightGreen, blue};
  t.button = {black, green};
  t.buttonFocused = {white, green};
  t.buttonHot = {yellow, green};
  t.buttonShadow = {black, lightGray};
  t.cluster = {black, cyan};
  t.clusterFocus = {white, cyan};
  t.clusterHot = {yellow, cyan};
  t.list = {black, cyan};
  t.listCursor = {white, green};
  t.listCursorDim = {white, cyan};
  t.listDir = {blue, cyan};
  t.helpFrame = {white, cyan};
  t.helpText = {black, cyan};
  t.helpKey = {white, cyan};
  t.shadow = {darkGray, black};
  return t;
}();

const Theme kDark = [] {
  Theme t{};
  t.name = U"Dark";
  t.desktopChar = U' ';
  t.desktop = {0x3A3A3A, 0x181818};
  t.menuBar = {0xCCCCCC, 0x2D2D2D};
  t.menuBarHot = {0x4FC1FF, 0x2D2D2D};
  t.menuSel = {0xFFFFFF, 0x094771};
  t.menuSelHot = {0x4FC1FF, 0x094771};
  t.menuDisabled = {0x6E6E6E, 0x2D2D2D};
  t.menuSelDisabled = {0x8A8A8A, 0x094771};
  t.statusBar = {0xFFFFFF, 0x007ACC};
  t.statusHot = {0xFFD866, 0x007ACC};
  t.statusErr = {0xFFFFFF, 0xC72E2E};
  t.frameActive = {0x569CD6, 0x1E1E1E};
  t.framePassive = {0x5A5A5A, 0x1E1E1E};
  t.frameIcon = {0x4EC9B0, 0x1E1E1E};
  t.title = {0xFFFFFF, 0x1E1E1E};
  t.frameDrag = {0x4EC9B0, 0x1E1E1E};
  t.text = {0xD4D4D4, 0x1E1E1E};
  t.selected = {0xFFFFFF, 0x264F78};
  t.synKeyword = {0x569CD6, 0x1E1E1E};
  t.synType = {0x4EC9B0, 0x1E1E1E};
  t.synComment = {0x6A9955, 0x1E1E1E};
  t.synString = {0xCE9178, 0x1E1E1E};
  t.synNumber = {0xB5CEA8, 0x1E1E1E};
  t.synPreproc = {0xC586C0, 0x1E1E1E};
  t.bracket = {0xFFFFFF, 0x515C6A};
  t.scrollBar = {0x5A5A5A, 0x252526};
  t.scrollThumb = {0x9E9E9E, 0x252526};
  t.dlgFrame = {0x569CD6, 0x2D2D30};
  t.dlgTitle = {0xFFFFFF, 0x2D2D30};
  t.dlgText = {0xCCCCCC, 0x2D2D30};
  t.dlgHot = {0x4FC1FF, 0x2D2D30};
  t.dlgIcon = {0x4EC9B0, 0x2D2D30};
  t.input = {0xFFFFFF, 0x3C3C3C};
  t.inputSel = {0xFFFFFF, 0x264F78};
  t.inputArrow = {0x4FC1FF, 0x3C3C3C};
  t.button = {0xFFFFFF, 0x3A3D41};
  t.buttonFocused = {0xFFFFFF, 0x0E639C};
  t.buttonHot = {0xFFD866, 0x3A3D41};
  t.buttonShadow = {0x151515, 0x2D2D30};
  t.cluster = {0xCCCCCC, 0x2D2D30};
  t.clusterFocus = {0xFFFFFF, 0x3C3C3C};
  t.clusterHot = {0x4FC1FF, 0x2D2D30};
  t.list = {0xCCCCCC, 0x252526};
  t.listCursor = {0xFFFFFF, 0x094771};
  t.listCursorDim = {0xFFFFFF, 0x37373D};
  t.listDir = {0x4EC9B0, 0x252526};
  t.helpFrame = {0x4EC9B0, 0x252526};
  t.helpText = {0xCCCCCC, 0x252526};
  t.helpKey = {0x4FC1FF, 0x252526};
  t.shadow = {0x5A5A5A, 0x0C0C0C};
  return t;
}();

}  // namespace

const Theme& classicTheme() { return kClassic; }
const Theme& darkTheme() { return kDark; }

}  // namespace tv
