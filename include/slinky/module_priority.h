// Module priority: the order the player puts the modules in that compete for the rotation, the hotbar and the
// attack button (GUI: the "Priority" button at the bottom left of the click GUI).
//
// While a module in the list is active, every module below it in the list stands down: no rotation, no hotbar
// switch, no clicks. Modules that are not in the list behave as they always did, below the listed ones for the
// rotation. The default list is Slinky's own order (Clutch, Block In, Knockback Displace, Aim Assist); with it
// every check here falls through to the original logic unchanged.
#pragma once

extern "C" {
bool priority_supported(void *module);          // can take part in the list
bool priority_blocked(void *module);            // a module above it in the list is active
void priority_active(void *module);             // it acts now: modules below it stand down for a moment
bool priority_rotation(void *module, unsigned slinky_priority);   // update_rotation_priority_peak, in list order
bool priority_outranks(void *module, void *other);                // both listed, module above other
bool priority_picking();                        // the click GUI is choosing modules for the list
void priority_toggle_member(void *module);      // add it to the list, or take it out
bool priority_is_member(void *module);
// For the Raven style's own page.
int priority_count();
void *priority_at(int rank);                    // null past the end
const char *priority_competes_for(void *module); // "rotation", "hotbar", ...
void priority_move(int from, int to);           // shifts the rows between
void priority_reset();                          // Slinky's own order, saved
void priority_save();                           // marks the profile changed and writes the settings
void module_priority_store(void *json_root);
void module_priority_restore(void *json_root);
}
