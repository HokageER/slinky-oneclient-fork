// The Raven B4 styles of Target HUD (raven_target_hud.cpp).
#pragma once
#include "slinky/jids.h"

extern "C" void raven_target_hud_gui(void *gui, void *window);
extern "C" void raven_target_hud_register(void *visitor);
// Every frame. style: 0 off, 1 Modern, 2 Legacy. True while the Raven renderer is in charge.
extern "C" bool raven_target_hud_sync(Jvm *jvm, unsigned style);
extern "C" void raven_target_hud_render_world(void *event);   // event 6: Render ESP
extern "C" void raven_target_hud_shutdown(void *event);       // event 0x1a: frees the GL objects
