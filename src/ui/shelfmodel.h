//-----------------------------------------------------------------------------
// The tool shelf's contents: NG's replacement for the old left toolbar (src/toolbar.cpp),
// grouped in sections, each button a command with its icon, menu label and key.
//-----------------------------------------------------------------------------
#ifndef SOLVESPACE_UI_SHELFMODEL_H
#define SOLVESPACE_UI_SHELFMODEL_H

#include <string>
#include <vector>
#include "keymap.h"
#include "solvespace.h"

namespace SolveSpace {
namespace Ui {

struct ShelfItem {
    Command     command;
    std::string icon;  // resource "icons/ng/<icon>.svg"
    std::string label; // the menu label without '&', e.g. "Line Segment"
    std::string keys;  // the first chord bound to the command, e.g. "L"; "" if none
};

struct ShelfSection {
    std::string            title; // "Sketch", "Constrain", "Groups", "Features", "View"
    std::vector<ShelfItem> items;
};

std::vector<ShelfSection> BuildShelf(const keymap::Keymap &keymap);
// The shelf's icon for a command (for pies and menus); "" if it has none.
std::string CommandIcon(Command c);

// Narrower than this, a window is taken for a phone's.
constexpr float CompactWidth = 600;

// How a window starts. A touch screen has no keys, so it gets the tool shelf and the touch
// hints in the status bar at any width; a window narrower than CompactWidth also hides the
// side panels.
struct StartLayout {
    bool compact; // the side panels start hidden
    bool shelf;   // the tool shelf is shown
    bool touch;   // the status bar shows gestures
};
StartLayout ChooseStartLayout(float windowWidth, bool touchScreen);

}
}

#endif
