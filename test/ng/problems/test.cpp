#include "solvespace.h"
#include "ui/problemsmodel.h"

#include "harness.h"

using namespace SolveSpace::Ui;

static hRequest Line() {
    for(Request &r : SK.request) {
        if(r.type == Request::Type::LINE_SEGMENT) return r.h;
    }
    return {};
}

static hConstraint Length(hRequest line, double mm) {
    Constraint c = {};
    c.type      = Constraint::Type::PT_PT_DISTANCE;
    c.group     = SS.GW.activeGroup;
    c.workplane = SS.GW.ActiveWorkplane();
    c.ptA       = line.entity(1);
    c.ptB       = line.entity(2);
    c.valA      = mm;
    return Constraint::AddConstraint(&c, /*rememberForUndo=*/false);
}

TEST_CASE(a_good_sketch_has_no_problems) {
    CHECK_LOAD("line.slvs");
    SS.checkClosedContour = false;
    CHECK_TRUE(BuildProblems().empty());
}

TEST_CASE(incompatible_constraints_are_listed_with_their_culprits) {
    CHECK_LOAD("line.slvs");
    hRequest line = Line();
    Constraint::Constrain(Constraint::Type::HORIZONTAL, Entity::NO_ENTITY, Entity::NO_ENTITY,
                          line.entity(0));
    Constraint::Constrain(Constraint::Type::VERTICAL, Entity::NO_ENTITY, Entity::NO_ENTITY,
                          line.entity(0));
    Length(line, 10);
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    std::vector<Problem> problems = BuildProblems();
    CHECK_TRUE(problems.size() == 1);
    CHECK_TRUE(problems[0].kind == Problem::Kind::UNSOLVABLE ||
               problems[0].kind == Problem::Kind::UNSATISFIED);
    CHECK_TRUE(problems[0].group == SS.GW.activeGroup);
    CHECK_FALSE(problems[0].culprits.empty());
    CHECK_FALSE(problems[0].canAllowRedundant);
}

TEST_CASE(a_dimension_using_an_unknown_name_is_listed) {
    // distance.slvs: two points in group 2, 10 mm apart (constraint 1).
    CHECK_LOAD("distance.slvs");
    Constraint *c = SK.GetConstraint(hConstraint{ 1 });
    c->expression = "w*2"; // no parameter is called w
    c->exprScale  = 1.0;
    SS.MarkGroupDirty(hGroup{ 2 });
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    std::vector<Problem> problems = BuildProblems();
    CHECK_TRUE(problems.size() == 1);
    CHECK_TRUE(problems[0].kind == Problem::Kind::UNKNOWN_NAME);
    CHECK_EQ_STR(problems[0].title, "unknown names");
    CHECK_TRUE(problems[0].culprits.size() == 1);
    CHECK_TRUE(problems[0].culprits[0] == hConstraint{ 1 });
}

TEST_CASE(redundant_constraints_offer_to_allow_them) {
    CHECK_LOAD("line.slvs");
    hRequest line = Line();
    Length(line, 10);
    Length(line, 10);
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    std::vector<Problem> problems = BuildProblems();
    CHECK_TRUE(problems.size() == 1);
    CHECK_TRUE(problems[0].kind == Problem::Kind::REDUNDANT);
    CHECK_TRUE(problems[0].canAllowRedundant);
    CHECK_TRUE(problems[0].culprits.size() >= 2);
}

TEST_CASE(an_open_contour_is_a_problem_when_contours_are_checked) {
    CHECK_LOAD("line.slvs"); // a lone line: not a closed contour
    SS.checkClosedContour = true;
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    std::vector<Problem> problems = BuildProblems();
    CHECK_TRUE(problems.size() == 1 && problems[0].kind == Problem::Kind::CONTOUR);
    SS.checkClosedContour = false;
    CHECK_TRUE(BuildProblems().empty());
}

TEST_CASE(a_problem_names_its_group_by_name_only) {
    // (P14) The group as the Outliner names it, not "g002-sketch-in-3d".
    CHECK_LOAD("line.slvs");
    hRequest line = Line();
    Length(line, 10);
    Length(line, 10);
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    std::vector<Problem> problems = BuildProblems();
    CHECK_TRUE(problems.size() == 1);
    if(problems.size() == 1) CHECK_EQ_STR(problems[0].groupName, SK.GetGroup(SS.GW.activeGroup)->name);
}

#if defined(HAVE_OCCT)
TEST_CASE(a_fillet_that_fails_is_a_problem) {
    CHECK_LOAD("../../group/fillet/box.slvs");
    SS.kernelKind = KernelKind::OCCT;
    SS.checkClosedContour = false;
    hGroup extrude = SK.groupOrder[SK.groupOrder.n - 1];
    SS.GW.ClearSelection();
    GraphicsWindow::Selection sel = {};
    sel.entity = SK.GetGroup(extrude)->Remap(hRequest{ 5 }.entity(0), Group::REMAP_TOP);
    SS.GW.selection.Add(&sel);
    Group::MenuGroup(Command::GROUP_FILLET);
    SS.SetFeatureSize(SS.GW.activeGroup, "50");
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    std::vector<Problem> problems = BuildProblems();
    CHECK_TRUE(problems.size() == 1);
    if(problems.size() == 1) {
        CHECK_TRUE(problems[0].kind == Problem::Kind::FEATURE);
        CHECK_TRUE(problems[0].group == SS.GW.activeGroup);
        CHECK_TRUE(problems[0].title.find("fillet failed") != std::string::npos);
    }
}
// #7: edges with no lines to constrain (a curved edge, or one beside a curved face) are a note
// in Problems: they can be snapped to, not constrained.
TEST_CASE(a_fillet_on_a_curved_edge_is_a_note) {
    CHECK_LOAD("../../group/fillet/box.slvs");
    SS.kernelKind = KernelKind::OCCT;
    SS.checkClosedContour = false;
    hGroup extrude = SK.groupOrder[SK.groupOrder.n - 1];
    // A hole through the box: a circle in its sketch.
    SS.GW.activeGroup = SK.groupOrder[1];
    hRequest c = SS.GW.AddRequest(Request::Type::CIRCLE, /*rememberForUndo=*/false);
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    SK.GetEntity(c.entity(1))->PointForceTo({ 5, 10, 0 });
    SK.GetEntity(c.entity(64))->DistanceForceTo(2);
    SS.GW.activeGroup = extrude;
    // Slanted: the hole's wall doesn't meet the top square, so its rim has no closed-form
    // circles (a square rim has, #7).
    SS.ChangeGroupOption(extrude, GroupOption::SKEWED);
    SK.GetParam(SK.GetGroup(extrude)->h.param(0))->val = 3;
    SS.MarkGroupDirty(extrude);
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    SS.GW.ClearSelection();
    GraphicsWindow::Selection sel = {};
    sel.entity = SK.GetGroup(extrude)->Remap(c.entity(0), Group::REMAP_TOP);
    SS.GW.selection.Add(&sel);
    Group::MenuGroup(Command::GROUP_FILLET);
    SS.SetFeatureSize(SS.GW.activeGroup, "0.5");
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    std::vector<Problem> problems = BuildProblems();
    CHECK_TRUE(problems.size() == 1);
    if(problems.size() == 1) {
        CHECK_TRUE(problems[0].kind == Problem::Kind::NOTE);
        CHECK_TRUE(problems[0].title.find("1 edge") != std::string::npos);
    }
}

TEST_CASE(an_edge_held_by_where_it_is_is_a_note) {
    // #6, AGENTS.md section 6: an edge picked on the solid, not as an entity, is found again
    // by its place, and Problems says so.
    CHECK_LOAD("../../group/fillet/box.slvs");
    SS.kernelKind = KernelKind::OCCT;
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    Group *box = SK.GetGroup(SS.GW.activeGroup);
    box->GenerateDisplayItems();
    GraphicsWindow::Selection sel = {};
    Vector p = Vector::From(10, 0, 15); // the box's side edge at x = 10, y = 0
    for(const SOutline &so : box->ShownOutlines().l) {
        if(so.edge != 0 && p.DistanceToLine(so.a, so.b.Minus(so.a)) < 1e-6 &&
           p.Minus(so.a).Dot(p.Minus(so.b)) <= 0) {
            sel.solidEdge      = so.edge;
            sel.solidEdgeGroup = box->h;
        }
    }
    CHECK_TRUE(sel.solidEdge != 0);
    SS.GW.ClearSelection();
    SS.GW.selection.Add(&sel);
    Group::MenuGroup(Command::GROUP_FILLET);
    SS.SetFeatureSize(SS.GW.activeGroup, "1");
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    std::vector<Problem> problems = BuildProblems();
    CHECK_TRUE(problems.size() == 1);
    if(problems.size() == 1) {
        CHECK_TRUE(problems[0].kind == Problem::Kind::NOTE);
        CHECK_TRUE(problems[0].title.find("1 edge") != std::string::npos);
        CHECK_TRUE(problems[0].title.find("where it is") != std::string::npos);
    }
}
#endif
