//-----------------------------------------------------------------------------
// Panel fields for values the model owns.
//-----------------------------------------------------------------------------
#ifndef SOLVESPACE_UI_FIELDS_H
#define SOLVESPACE_UI_FIELDS_H

#include <functional>
#include <string>

namespace SolveSpace {
namespace Ui {

// A text field showing the model's value until it is edited; Enter (or leaving the field
// after editing) sets *run to apply the text after the frame, but only if it differs from the
// value shown: a value shown rounded (16.49 for 16.4924) is never changed by an Enter alone.
// `suffix` (a unit) is shown after the field.
void ValueField(const char *label, const std::string &value, std::function<void()> *run,
                std::function<void(std::string)> apply, const char *suffix = nullptr);

// A press on the canvas ends a field being typed in: its text goes where it was typed for
// (if it was changed), now, before the press acts.
void CommitTypedField();

// A colour swatch labelled `label` that opens a picker. Returns true while the colour changes,
// with the new colour in rgb; *gestureStart is true for the first change of a click or drag,
// so the caller can make the whole gesture one undo step.
bool ColourField(const char *label, const float current[3], float rgb[3], bool *gestureStart);

// A translated label with an id that stays the same in every language: LabelId(_("delete"),
// "##joint-delete") is "delete##joint-delete" in English and "löschen##joint-delete" in German.
std::string LabelId(const char *text, const char *id);

}
}

#endif
