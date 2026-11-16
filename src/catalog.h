#pragma once

#include "items.h"

// The items the panel offers and names: items.h's list, as the game itself has
// it right now. Some players run other mods that add items to the game - new
// ids past the last one, or the placeholder records ("BOTU") put to use - and
// those mods have to give the game the records and names it draws them with,
// in its item table and its name lookup (game::refresh_item_tables). So the
// catalog reads both from the game once a second and:
// - lists an id items.h knows under items.h's name, as long as the game still
//   calls it that (items.h only adds the bracketed names that tell items apart);
// - lists an id the game names differently, or one items.h has no item for,
//   under the game's name, with the game's own kind and slot maximum - marked
//   as another mod's;
// - lists a record past the game's last as shipped as "item 0xNN" when its name
//   cannot be read (a mod that answers the lookup in code of its own).
// Without the game's tables (another build) it is items.h alone.
//
// The catalog is rebuilt on the main thread and published whole, so any
// thread may read it.
namespace re3cc::catalog {

const char* name(int id);         // its name, or "item 0xNN"
int bank(int id);                 // the panel's tab (items::Bank)
bool counts(int id);              // a slot of it holds more than one (a count worth showing)
items::Quantity quantity(int id, int count);  // " x12", or nothing
bool listed(int id);              // the pickers offer it
bool from_mod(int id);            // listed from the game's own tables, not items.h's
bool listed_before(int a, int b); // bank by bank, by name within a bank
const int* order(int* n);         // every listed id in that order

void tick();  // main thread, once the game is discovered

}  // namespace re3cc::catalog
