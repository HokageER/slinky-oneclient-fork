// "Myau" style of Mod Overlay and Notifications (src/logic/visual/myau_style.cpp).
#pragma once
#include "slinky/jnienv.h"

// Java errors. The first clears and logs a pending exception. The second logs the first error text a renderer
// returned, and is true when the call succeeded.
extern "C" void hud_log_exception(JNIEnv *env, const char *who);
extern "C" bool hud_call_succeeded(JNIEnv *env, jstring error, const char *who, bool *logged);

// What switched a module. Kept in the module's unused byte at +0x15 from the toggle request until its
// toggle event: Myau alerts only for key binds, and plays the sound only for key binds and clicks.
enum { MYAU_TOGGLE_OTHER = 0, MYAU_TOGGLE_CLICK = 1, MYAU_TOGGLE_KEY = 2 };
static inline void myau_mark_toggle(void *module, unsigned char enabled, int source) {
    unsigned char *m = (unsigned char *)module;
    if (m[0x14] != enabled) m[0x15] = (unsigned char)source;
}

extern "C" bool overlay_replaced();             // Mod Overlay is set to Myau or Raven (and its renderer works)
extern "C" bool myau_notifications_active();    // Notifications is set to Myau

// Settings UI. Each draws the Style choice and returns true when it drew the chosen style's settings too.
extern "C" bool myau_overlay_gui(void *gui, void *window);
extern "C" bool myau_notifications_gui(void *gui, void *window);
extern "C" void myau_overlay_register(void *visitor);
extern "C" void myau_notifications_register(void *visitor);

// Notification events in Myau's wording.
extern "C" void myau_module_toggled(void *module, unsigned char on);
extern "C" void myau_profile_event(unsigned status, const char *name);
extern "C" void myau_error(const char *message, int code);
extern "C" void myau_friend_event(bool added, const char *name);

extern "C" void myau_blink_reset();
extern "C" void myau_blink_packet(void *jvm, void *packet);
