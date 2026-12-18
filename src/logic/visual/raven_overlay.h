// The Raven B4 style of Mod Overlay (raven_overlay.cpp).
#pragma once
#include "slinky/jnienv.h"

extern "C" void raven_overlay_gui(void *gui, void *window);
extern "C" void raven_overlay_register(void *visitor);
extern "C" bool raven_overlay_ready();                                                 // its renderer works
extern "C" void raven_overlay_frame(JNIEnv *env, jobject minecraft, double now);      // draws the list
extern "C" void raven_overlay_stop(JNIEnv *env);                                       // the list is off or has another style

// Enabled modules the overlay shows, as "name\nsuffix\n" pairs without the character `skip`. Returns the length.
extern "C" unsigned overlay_module_list(char *list, unsigned capacity, char skip);     // myau_style.cpp
