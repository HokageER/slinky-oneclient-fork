#pragma once
#include "slinky/engine.h"
struct SigmaRGB {float r,g,b;};
struct SigmaStyle {float x,y,dx,dy,scale,opacity,panel_alpha,rounding,text_size,speed;SigmaRGB text,panel,accent;bool background,shadow,animations,details;unsigned font;};
enum SigmaElement {SIG_WATERMARK,SIG_TABGUI,SIG_COMPASS,SIG_KEYS,SIG_INFO,SIG_INVENTORY,SIG_EFFECTS,SIG_SCOREBOARD,SIG_TARGET,SIG_LIST,SIG_NOTES,SIG_WORLD,SIG_COUNT};
struct SigmaGameData {char text[34][256];float numbers[16];};
extern "C" {
extern const char sigma_settings_folder[];
extern bool sigma_gui_deferred,sigma_gui_light_controls;
void *sigma_descriptor(unsigned);
SigmaStyle sigma_style(int);
bool sigma_element_enabled(int);
void sigma_style_gui(int,void *,void *);
void sigma_style_settings(int,void *);
void sigma_font(void *,unsigned);
int sigma_font_id(void *,unsigned);
void sigma_frame_tick();
void sigma_key_event(int,bool,bool);
bool sigma_input(int,bool);
void sigma_game_read(void *,void *,SigmaGameData *);
void sigma_items_configure(float,float,float,float,float,float,bool);
bool sigma_inventory_enabled();
bool sigma_world_enabled();
SigmaRGB sigma_world_color(SigmaRGB,bool,bool);
void sigma_target_draw(void *);
unsigned sigma_notification_limit();
SigmaRGB sigma_disabled_colour();
void sigma_notification_sound(int);
bool sigma_notification_stacking();
bool sigma_notifications_audible();
void sigma_audio_play(int,float);
void sigma_audio_stop();
void sigma_audio_warmup();
void sigma_audio_set_custom(bool);
void sigma_audio_set_stacking(bool);
void sigma_audio_reload();
void sigma_audio_open_folder();
unsigned sigma_audio_custom_count();
bool sigma_audio_update_selection();
void sigma_audio_custom_gui(void *,void *);
void sigma_audio_custom_settings(void *);
void sigma_clickgui_options(void *,void *);
void sigma_clickgui_settings(void *);
void sigma_clickgui_frame(void *,void *,void *,void *);
bool sigma_clickgui_input(void *,void *);
}
