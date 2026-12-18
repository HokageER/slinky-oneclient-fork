// Vape v4's ClickGUI as a style of the GUI module (src/logic/visual/vape_click_gui.cpp). Drawn natively with NanoVG.
#pragma once

extern "C" bool vape_click_gui_selected();                              // the GUI style is "Vape" (raven_click_gui.cpp)
extern "C" bool vape_click_gui_active();                                // selected, and its fonts and icons loaded
extern "C" bool vape_click_gui_collect(int widget, const void *setting); // true: listed for the Vape GUI, draw nothing
extern "C" bool vape_click_gui_frame(void *window);                     // true: drew the GUI this frame
extern "C" bool vape_click_gui_input(const void *event);                // true: used up by the GUI
extern "C" bool vape_click_gui_lets_through(int code, bool down);       // may the game see this key?
extern "C" void vape_click_gui_settings(void *gui, void *window);       // its settings on the GUI module's page
extern "C" void vape_click_gui_visit(void *visitor);                    // settings and frame places, in "raven_click_gui"
