//-----------------------------------------------------------------------------
// The status/HUD bar's content.
//-----------------------------------------------------------------------------
#include "solvespace.h"
#include "ui/statusmodel.h"

namespace SolveSpace {
namespace Ui {

static void AddHint(StatusModel *m, const keymap::Keymap &km, const char *command,
                    const char *label) {
    auto chords = km.ChordsFor(command);
    if(chords.empty()) return;
    // Show the plainest binding (Esc rather than Alt+A).
    const keymap::Chord *best = &chords[0];
    for(const keymap::Chord &c : chords) {
        if(!c.ctrl && !c.alt && !c.shift) {
            best = &c;
            break;
        }
    }
    m->hints.push_back({ keymap::FormatChord(*best), label });
}

StatusModel BuildStatus(const keymap::Keymap &km, const std::string &modalTool,
                        const std::vector<KeyHint> &modalHints, bool touch) {
    StatusModel m;
    if(!modalTool.empty()) {
        m.tool  = modalTool;
        m.hints = modalHints;
    } else if(SS.GW.pending.operation != GraphicsWindow::Pending::NONE) {
        if(SS.GW.pending.description) m.tool = SS.GW.pending.description;
        m.hints = modalHints;
        if(touch) {
            m.hints.push_back({ _("Hold"), _("Cancel") }); // a long press is a right click
        } else {
            AddHint(&m, km, "unselect-all", _("Cancel"));
        }
    } else if(touch) {
        // The gestures of platform/sdl/touchgestures.h.
        m.hints = { { _("2 fingers"), _("Pan, zoom") },
                    { "3", _("Orbit") },
                    { _("Hold"), _("Menu") } };
    } else {
        AddHint(&m, km, "ui.command-palette", _("Commands"));
        AddHint(&m, km, "ui.pie-add", _("Add"));
        AddHint(&m, km, "ui.pie-constrain", _("Constrain"));
        AddHint(&m, km, "ui.smart-dimension", _("Dimension"));
        AddHint(&m, km, "ui.grab", _("Grab"));
        AddHint(&m, km, "ui.toggle-sketch", _("Sketch"));
        AddHint(&m, km, "ui.pie-view", _("Views"));
    }
    if(Group *g = SK.group.FindByIdNoOops(SS.GW.activeGroup)) {
        m.group = g->name;
        m.dof   = g->solved.dof;
        switch(g->solved.how) {
            case SolveResult::OKAY:                     m.solve = _("Solved"); break;
            case SolveResult::REDUNDANT_OKAY:           m.solve = _("Redundant"); break;
            case SolveResult::DIDNT_CONVERGE:
            case SolveResult::REDUNDANT_DIDNT_CONVERGE: m.solve = _("Didn't converge"); break;
            case SolveResult::TOO_MANY_UNKNOWNS:        m.solve = _("Too many unknowns"); break;
            case SolveResult::UNKNOWN_NAME:             m.solve = _("Unknown name"); break;
        }
        m.solveProblem = g->solved.how != SolveResult::OKAY;
    }
    return m;
}

}
}
