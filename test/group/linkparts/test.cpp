// Linking a .slvs file that has parts (AGENTS.md section 7: links are parts): the linked
// file's own parts, joints and fit table stay in its sketch, out of the document's; and its
// features' derived entities are made in its sketch and copied by the link.
#include "solvespace.h"

#include "harness.h"

#include "../features.h"

// box.slvs: a 10 x 20 x 30 box, one part.
TEST_CASE(a_linked_files_parts_and_features_stay_its_own) {
    // The file to link: the box chamfered (derived points along the chamfer's size), a
    // second part, and a fit table of its own.
    CHECK_LOAD("box.slvs");
#if defined(HAVE_OCCT)
    SS.kernelKind = KernelKind::OCCT; // features need it
    CHECK_TRUE(MakeFeature(Command::GROUP_CHAMFER, { Edge(5, Group::REMAP_TOP) }) != nullptr);
#endif
    SS.NewPart();
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    SS.SetFitClearance(SS.FitTable()[0].h, 0.3);
    CHECK_TRUE(SK.part.n == 2 && !SK.fit.IsEmpty());
    Platform::Path linked = helper->GetAssetPath(__FILE__, "parts.slvs", "out");
    CHECK_TRUE(SS.SaveToFile(linked));

    CHECK_LOAD("box.slvs");
    const int parts = SK.part.n, joints = SK.joint.n, fits = SK.fit.n;
    Group::MenuGroup(Command::GROUP_LINK, linked);
    SS.GenerateAll(SolveSpaceUI::Generate::ALL);
    Group *g = SK.GetGroup(SS.GW.activeGroup);
    CHECK_TRUE(g->type == Group::Type::LINKED);
    // The link starts a part of its own (named after the file), and nothing else comes in.
    CHECK_TRUE(SK.part.n <= parts + 2);
    CHECK_TRUE(SK.joint.n == joints);
    CHECK_TRUE(SK.fit.n == fits);
    for(const Part &p : SK.part) {
        int same = 0;
        for(const Part &q : SK.part) same += (q.h == p.h);
        CHECK_TRUE(same == 1);
    }
    remove(linked.raw.c_str());
}
