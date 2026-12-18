// Raven B4's ClickGUI as a style of the GUI module (src/logic/visual/raven_click_gui.cpp).
#pragma once

enum RavenWidget { RAVEN_LABEL, RAVEN_TOGGLE, RAVEN_SLIDER, RAVEN_RANGE, RAVEN_CHOICE, RAVEN_COLOUR, RAVEN_LIST };

// First line of every settings widget. True: the setting was listed for Raven's GUI, draw nothing.
extern "C" bool raven_click_gui_collect(int widget, const void *setting);

extern "C" bool raven_click_gui_active();                                // the style is selected and its renderer works
extern "C" bool raven_click_gui_input(const void *event);                // true: used up by the GUI
extern "C" bool raven_click_gui_lets_through(int code, bool down);       // may the game see this key?
extern "C" void raven_click_gui_shutdown(void *event);
extern "C" bool raven_click_gui_settings(void *gui, void *window);       // draws the style choice. False: Default is selected

// Style, its settings and the panel positions. Kept in the global settings, not in profiles.
extern "C" void raven_click_gui_store(void *json_root);
extern "C" void raven_click_gui_restore(void *json_root);
