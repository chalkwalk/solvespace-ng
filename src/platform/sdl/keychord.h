//-----------------------------------------------------------------------------
// Translation of SDL key events and legacy menu accelerators into keymap chords.
//-----------------------------------------------------------------------------
#ifndef SOLVESPACE_SDL_KEYCHORD_H
#define SOLVESPACE_SDL_KEYCHORD_H

#include <optional>
#include <SDL3/SDL_keycode.h>
#include <SDL3/SDL_scancode.h>
#include "keymap.h"
#include "solvespace.h"

namespace SolveSpace {
namespace Platform {

// base     = keycode with no modifiers (SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false))
// produced = keycode with the event's modifiers, including the AltGr level (SDL_KMOD_MODE)
//            when Right Alt is held: SDL_GetKeyFromScancode(sc, mod | MODE-if-RALT, false)
// scancode: the key's place, for layouts whose letters aren't Latin (Cyrillic, Greek...):
// their letter keys stand for the US letter in the same place.
std::optional<keymap::Chord> ChordFromKey(SDL_Keycode base, SDL_Keycode produced, SDL_Keymod mod,
                                          SDL_Scancode scancode = SDL_SCANCODE_UNKNOWN);
std::optional<keymap::Chord> ChordFromAccelerator(const KeyboardEvent &accel);

}
}

#endif
