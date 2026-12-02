#include "solvespace.h"

#include "harness.h"

// angle.slvs is a right triangle: a horizontal line 100 mm long, a vertical
// line, and a third line closing them, with an angle constraint (handle 7)
// between that third line and the horizontal one.
static const hConstraint HANGLE = { 7 };

// Change the value of a dimension and re-solve, the same way that the GUI
// does after the user edits one.
static SolveResult SetValueAndSolve(hConstraint hc, double value) {
    Constraint *c = SK.GetConstraint(hc);
    hGroup hg = c->group;
    c->valA = value;
    SS.MarkGroupDirty(hg);
    SS.GenerateAll();
    return SK.GetGroup(hg)->solved.how;
}

TEST_CASE(failed_solve_keeps_constraints) {
    CHECK_LOAD("angle.slvs");

    const int constraints = SK.constraint.n;
    const int requests = SK.request.n;

    // No triangle like this one has a 95 degree angle there -- the direction
    // cosine is 100/sqrt(100^2 + h^2), which is positive for every h, and the
    // cosine of 95 degrees is not -- so the solver gives up, and marks the
    // constraints whose equations it couldn't satisfy so that they can be
    // reported. Those marks used to be mistaken for delete-me tags by the
    // prune pass that runs with the next regeneration, which silently
    // destroyed exactly the constraints that had failed. Either of the
    // didn't-converge results reaches the marking path, so don't insist on
    // which one.
    SolveResult how = SetValueAndSolve(HANGLE, 95.0);
    CHECK_TRUE(how == SolveResult::DIDNT_CONVERGE ||
               how == SolveResult::REDUNDANT_DIDNT_CONVERGE);

    // The sketch is still all there, so the value that couldn't be solved is
    // still on screen to be corrected.
    CHECK_TRUE(SK.constraint.n == constraints);
    CHECK_TRUE(SK.request.n == requests);
    Constraint *c = SK.constraint.FindByIdNoOops(HANGLE);
    CHECK_TRUE(c != NULL);
    CHECK_EQ_EPS(c->valA, 95.0);
}

// The property browser can be left showing a group that is gone (a phone's web build
// crashed with "Cannot find handle" in ShowGroupInfo after an extrusion); it goes back to
// the list of groups instead.
TEST_CASE(browser_showing_a_group_that_is_gone_shows_the_list) {
    CHECK_LOAD("angle.slvs");
    for(TextWindow::Screen screen :
        { TextWindow::Screen::GROUP_INFO, TextWindow::Screen::GROUP_SOLVE_INFO }) {
        SS.TW.GoToScreen(screen);
        SS.TW.shown.group = hGroup{ 0x7777 };
        SS.TW.Show();
        CHECK_TRUE(SS.TW.shown.screen == TextWindow::Screen::LIST_OF_GROUPS);
    }
}

// A new group that fails a dependency is pruned by its own first regeneration (here an
// extrusion of a workplane that is gone). Making it used the group after that, and so
// read freed memory or aborted with "Cannot find handle".
TEST_CASE(a_new_group_pruned_at_once_leaves_a_valid_active_group) {
    CHECK_LOAD("angle.slvs");
    Group *active = SK.GetGroup(SS.GW.activeGroup);
    active->activeWorkplane = hEntity{ 0x77770000 };
    const int groups = SK.group.n;
    Group::MenuGroup(Command::GROUP_EXTRUDE);
    CHECK_TRUE(SK.group.n == groups);
    CHECK_TRUE(SK.group.FindByIdNoOops(SS.GW.activeGroup) != NULL);
    // The browser isn't left on the group that's gone.
    CHECK_TRUE(SS.TW.shown.screen != TextWindow::Screen::GROUP_INFO ||
               SK.group.FindByIdNoOops(SS.TW.shown.group) != NULL);
}

// Step Dimension changes its dimension a step a frame. A dimension deleted in the meantime
// (undo, a prune) stops it: the steps went on through a pointer to where it had been, which
// the next constraint added can take. In angle.slvs, constraint 6 is the 100 mm length.
TEST_CASE(step_dimension_stops_when_its_dimension_is_gone) {
    CHECK_LOAD("angle.slvs");
    const hConstraint hlength = { 6 };
    SS.TW.shown.constraint = hlength;
    SS.TW.stepDim.finish   = 50;
    SS.TW.stepDim.steps    = 10;
    TextWindow::ScreenStepDimGo(0, 0);
    SS.TW.stepDim.timer->onTimeout();
    CHECK_TRUE(SS.TW.stepDim.step == 2);
    CHECK_EQ_EPS(SK.GetConstraint(hlength)->valA, 95);
    SK.constraint.RemoveById(hlength);
    SS.TW.stepDim.timer->onTimeout();
    CHECK_TRUE(SS.TW.stepDim.step == 2); // stopped
}
