// Parts in the app (M4a): a second part sketched on the first part's top, both shown, faces
// of either picked, the part renamed in Properties (box.slvs: a 10 x 20 x 30 box).
#include "../uitest.h"
#include "harness.h"

using namespace SolveSpace::UiTest;

static Group *Active() {
    return SK.GetGroup(SS.GW.activeGroup);
}

TEST_CASE(ng_designs_a_second_part_on_the_first) {
    CHECK_LOAD("box.slvs");
    hGroup  box = SS.GW.activeGroup;
    hEntity top = Active()->Remap(Entity::NO_ENTITY, Group::REMAP_TOP);
    hEntity front = Active()->Remap(hRequest{ 5 }.entity(0), Group::REMAP_LINE_TO_FACE);
    Driver::Key("Shift+7");
    ClickAt(At({ 5, 10, 30 }));
    CHECK_TRUE(SS.GW.IsSelected(top));
    CHECK_TRUE(Driver::ClickMenu({ "New Group", "New Part" }));
    CHECK_TRUE(SK.part.n == 2);
    hPart lid = Active()->PartOf();
    CHECK_TRUE(lid != Part::FIRST);
    CHECK_TRUE(Active()->subtype == Group::Subtype::WORKPLANE_BY_FACE);
    Driver::Key("R");
    ClickAt(At({ 2, 2, 30 }));
    ClickAt(At({ 8, 18, 30 }));
    Driver::Key("Escape");
    Driver::Key("E");
    CHECK_TRUE(Active()->type == Group::Type::EXTRUDE && Active()->PartOf() == lid);
    // The first part is still shown, and its faces can be picked from the second.
    CHECK_TRUE(SS.GW.OtherPartSolids().size() == 1);
    CHECK_TRUE(SS.GW.OtherPartSolids()[0]->h == box);
    Driver::Key("Shift+1");
    Driver::Key("Shift+7");
    Driver::Key("Home");
    ClickAt(At({ 5, 0, 10 }));
    CHECK_TRUE(SS.GW.IsSelected(front));
    // Properties names the part.
    Driver::Key("Escape");
    CHECK_TRUE(EditField("part-name", "lid"));
    CHECK_EQ_STR(SS.PartName(lid), "lid");
}

TEST_CASE(ng_gives_a_part_a_material_and_lists_the_parts) {
    CHECK_LOAD("box.slvs");
    Driver::Key("Escape");
    CHECK_TRUE(RevealIn("Properties", "part-material-PETG"));
    CHECK_TRUE(Driver::ClickItem("part-material-PETG"));
    CHECK_EQ_EPS(SS.PartDensity(Part::FIRST), 1.27);
    CHECK_TRUE(Driver::ClickMenu({ "Inspect", "Parts List..." }));
    CHECK_TRUE(!Driver::Dialogs().empty());
    CHECK_TRUE(Driver::Dialogs().back().message.find("PETG") != std::string::npos);
}

namespace {

// The box and a 6 x 16 x 2 lid on its top, drawn and extruded from the keyboard; the lid's part.
hPart LidFromTheKeyboard() {
    Driver::Key("Shift+7");
    ClickAt(At({ 5, 10, 30 }));
    Driver::ClickMenu({ "New Group", "New Part" });
    hPart lid = Active()->PartOf();
    Driver::Key("R");
    ClickAt(At({ 2, 2, 30 }));
    ClickAt(At({ 8, 18, 30 }));
    Driver::Key("Escape");
    Driver::Key("E");
    Driver::Key("Escape");
    SS.RenamePart(lid, "lid");
    return lid;
}

bool Exists(const Platform::Path &path) {
    FILE *f = OpenFile(path, "rb");
    if(f) fclose(f);
    return f != nullptr;
}

}

// File ▸ Export Parts writes a file per part beside the chosen name; as a 3MF, one file, laid
// flat when Preferences says so; File ▸ Export Assembly writes one STEP of them all.
TEST_CASE(ng_exports_the_parts_from_the_file_menu) {
    CHECK_LOAD("box.slvs");
    SS.SetKernel(KernelKind::OCCT);
    hPart lid = LidFromTheKeyboard();
    CHECK_TRUE(lid != Part::FIRST && SS.PartSolid(lid) != nullptr);
    Platform::Path dir = Driver::ConfigDir();
    Driver::QueueFile(dir.Join("case.stl"));
    CHECK_TRUE(Driver::ClickMenu({ "File", "Export", "Parts, One File Each..." }));
    CHECK_TRUE(Exists(dir.Join("case-Part-1.stl")));
    CHECK_TRUE(Exists(dir.Join("case-lid.stl")));
    // Laid flat, in one 3MF.
    CHECK_TRUE(Driver::ClickMenu({ "Edit", "Preferences..." }));
    CHECK_TRUE(Driver::ClickItem("Display")); // fold the long first section
    CHECK_TRUE(Driver::ClickItem("Export"));
    CHECK_TRUE(RevealIn("Preferences", "lay parts flat on export"));
    CHECK_TRUE(Driver::ClickItem("lay parts flat on export"));
    CHECK_TRUE(SS.exportLayFlat);
    CHECK_TRUE(ClosePanel("Preferences")); // its Export section shares the menu's label
    Driver::QueueFile(dir.Join("case.3mf"));
    CHECK_TRUE(Driver::ClickMenu({ "File", "Export", "Parts, One File Each..." }));
    CHECK_TRUE(Exists(dir.Join("case.3mf")));
    // The whole assembly.
    Driver::QueueFile(dir.Join("assembly.step"));
    CHECK_TRUE(Driver::ClickMenu({ "File", "Export", "Assembly (STEP)..." }));
    CHECK_TRUE(Exists(dir.Join("assembly.step")));
    int saves = 0;
    for(const Driver::DialogRecord &d : Driver::Dialogs()) saves += d.kind == "save";
    CHECK_TRUE(saves == 3);
}

// New Group ▸ Link Part takes a saved file, which comes in as a part of its own.
TEST_CASE(ng_links_a_saved_file_as_a_part) {
    CHECK_LOAD("box.slvs");
    Platform::Path saved = Driver::ConfigDir().Join("block.slvs");
    CHECK_TRUE(SS.SaveToFile(saved));
    int parts = (int)SS.PartOrder().size();
    Driver::QueueFile(saved);
    CHECK_TRUE(Driver::ClickMenu({ "New Group", "Link Part..." }));
    CHECK_TRUE(Active()->type == Group::Type::LINKED);
    CHECK_TRUE((int)SS.PartOrder().size() == parts + 1);
    CHECK_TRUE(SS.PartName(Active()->PartOf()).find("block") != std::string::npos);
}
