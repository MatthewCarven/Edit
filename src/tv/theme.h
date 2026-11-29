#pragma once
// Colour schemes. Views ask the theme for a role ("dialog text"), never for a
// raw colour, so a theme switch recolours everything.

#include "tv/screen.h"

namespace tv {

struct Theme {
  const char32_t* name;

  char32_t desktopChar;
  Attr desktop;

  Attr menuBar, menuBarHot;
  Attr menuSel, menuSelHot, menuDisabled, menuSelDisabled;
  Attr statusBar, statusHot, statusErr;

  Attr frameActive, framePassive, frameIcon, title;
  Attr frameDrag;  // a window being moved or resized
  Attr text, selected;
  Attr synKeyword, synType, synComment, synString, synNumber, synPreproc;  // syntax colouring
  Attr bracket;  // the bracket matching the one at the cursor
  Attr scrollBar, scrollThumb;

  Attr dlgFrame, dlgTitle, dlgText, dlgHot, dlgIcon;
  Attr input, inputSel, inputArrow;
  Attr button, buttonFocused, buttonHot, buttonShadow;
  Attr cluster, clusterFocus, clusterHot;   // check boxes and radio buttons
  Attr list, listCursor, listCursorDim, listDir;  // list boxes

  Attr helpFrame, helpText, helpKey;

  Attr shadow;
};

const Theme& classicTheme();  // Borland blue
const Theme& darkTheme();

}  // namespace tv
