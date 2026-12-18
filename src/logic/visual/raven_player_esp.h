// Raven style of Player ESP (raven_player_esp.cpp, targethud/RavenPlayerEsp.java).
#pragma once
#include "slinky/jnienv.h"

// Draws the Style choice; true when Raven is chosen and its settings were drawn instead of the Default ones.
extern "C" bool raven_player_esp_gui(void *gui, void *window);
extern "C" void raven_player_esp_register(void *visitor);
// The Raven style is chosen and its renderer works. Default draws otherwise.
extern "C" bool raven_player_esp_active();
// Once a tick: settings and the players to draw. ctx: the tick's Ctx.
extern "C" void raven_player_esp_tick(void *ctx);
// Every frame in the world pass. cam: where the world is drawn from (x, y, z).
extern "C" void raven_player_esp_render(void *ctx, const double *cam, float partial);
// Module list suffix: the chosen Type.
extern "C" const char *raven_player_esp_suffix();
extern "C" void raven_player_esp_attach(JNIEnv *env, jclass type);
extern "C" void raven_player_esp_detach(JNIEnv *env);
