// Sigma style of the Notifications module (Style: Default / Myau / Sigma).
//
// From the Slinky-Notifications pack (the Notifications element of the Sigma/Jello HUD): its card settings
// (position, scale, colours, font, animations), Maximum visible notifications, the disabled / error colour and the
// notification sounds (built-in cues or custom WAV files from %USERPROFILE%\.slinky\sounds).
// Changed for this tree: no separate "Sigma HUD" module and no on/off switch of its own; the Notifications
// module's Style choice selects it (myau_style.cpp), and its settings are saved in the Notifications module's
// profile entry with the prefix "sigma_". The cards themselves are drawn in notifications.cpp.
#include "slinky/sigma.h"
#include "nanovg.h"
#include "sigma_assets.inc"
struct Toggle {void *reserved[2];const char *label;unsigned char value,saved,pad[6];};
struct Number {void *reserved[2];const char *label,*format;float step,display,min,max,value,saved;};
struct Colour {const char *label;SigmaRGB value,saved;};
struct Choice {void *reserved[3];const char *label;unsigned count,pad;const char **names;unsigned value,saved;unsigned char optional,tail[7];};
struct Style {Number x,y,dx,dy,scale,opacity,panel_alpha,rounding,size,speed;Colour text,panel,accent;Toggle background,shadow,animations;Choice font;};

extern "C" bool sigma_notifications_style();          // myau_style.cpp: the Notifications Style is Sigma
extern "C" double time_now();

static Style style;
static const char *font_names[]={"Helvetica Light","Helvetica Medium"};
static Toggle sound_on,sound_stack,sound_custom,sound_reload,sound_folder;
static Number sound_volume,sound_delay,note_limit;
static Colour disabled_color;
static bool initialized;
static Number number(const char *label,float lo,float hi,float value,float step=1,const char *fmt="%.0f"){return {{},label,fmt,step,1,lo,hi,value,value};}
static Toggle toggle(const char *label,bool value){return {{},label,(unsigned char)value,(unsigned char)value,{}};}
static void initialize(){
    if(initialized)return;initialized=true;auto &s=style;
    // Defaults as in the pack: bottom right, 12 px in, 18 px up.
    s.x=number("Horizontal position (%)",0,100,100);s.y=number("Vertical position (%)",0,100,100);
    s.dx=number("Horizontal offset",-500,500,-12);s.dy=number("Vertical offset",-500,500,-18);
    s.scale=number("Scale",.4f,2.5f,1,.05f,"%.2fx");s.opacity=number("Opacity (%)",0,100,100);s.panel_alpha=number("Background opacity (%)",0,100,76);
    s.rounding=number("Corner radius",0,30,8);s.size=number("Text size",10,32,18);s.speed=number("Animation duration (ms)",0,1000,150,10);
    s.text={"Text colour",{.996f,.996f,.996f},{.996f,.996f,.996f}};s.panel={"Panel colour",{.004f,.004f,.004f},{.004f,.004f,.004f}};s.accent={"Accent colour",{.24f,.88f,.54f},{.24f,.88f,.54f}};
    s.background=toggle("Show background",true);s.shadow=toggle("Soft shadow",true);s.animations=toggle("Animations",true);s.font={{},"Font",2,0,font_names,0,0,0,{}};
    sound_on=toggle("Notification sounds",true);sound_stack=toggle("Sound stacking (per module)",false);sound_custom=toggle("Use custom WAV sounds",false);
    sound_reload=toggle("Reload custom sounds",false);sound_folder=toggle("Open sound folder",false);
    sound_volume=number("Sound volume (%)",0,100,50);sound_delay=number("Sound delay (ms)",0,2000,0,10);note_limit=number("Maximum visible notifications",1,10,5);
    disabled_color={"Disabled / error colour",{.98f,.25f,.2f},{.98f,.25f,.2f}};
}
extern "C" SigmaStyle sigma_style(int){initialize();auto &s=style;return {s.x.value,s.y.value,s.dx.value,s.dy.value,s.scale.value,s.opacity.value*.01f,s.panel_alpha.value*.01f,s.rounding.value,s.size.value,s.speed.value,s.text.value,s.panel.value,s.accent.value,s.background.value!=0,s.shadow.value!=0,s.animations.value!=0,false,s.font.value};}
extern "C" bool sigma_element_enabled(int id){return id==SIG_NOTES&&sigma_notifications_style();}
extern "C" unsigned sigma_notification_limit(){initialize();return (unsigned)note_limit.value;}
extern "C" SigmaRGB sigma_disabled_colour(){initialize();return disabled_color.value;}

// Settings page (below the Style choice) and the profile keys.
extern "C" void sigma_notifications_gui(void *g,void *w){
    initialize();auto &s=style;
    W_label(g,w,"Cards");
    W_slider(w,g,&s.x);W_slider(w,g,&s.y);W_slider(w,g,&s.dx);W_slider(w,g,&s.dy);W_slider(w,g,&s.scale);W_slider(w,g,&s.opacity);W_slider(w,g,&s.panel_alpha);W_slider(w,g,&s.rounding);
    W_slider(w,g,&s.size);W_enumw(w,g,&s.font);W_color(w,g,&s.text);W_color(w,g,&s.panel);W_color(w,g,&s.accent);W_color(w,g,&disabled_color);
    W_bool(w,g,&s.background);W_bool(w,g,&s.shadow);W_bool(w,g,&s.animations);W_slider(w,g,&s.speed);W_slider(w,g,&note_limit);
    W_label(g,w,"Sounds");
    W_bool(w,g,&sound_on);W_bool(w,g,&sound_stack);W_slider(w,g,&sound_volume);W_slider(w,g,&sound_delay);W_bool(w,g,&sound_custom);W_bool(w,g,&sound_folder);W_bool(w,g,&sound_reload);sigma_audio_custom_gui(g,w);
}
extern "C" void sigma_notifications_register(void *v){
    initialize();auto &s=style;
    R_num(v,"sigma_x",&s.x);R_num(v,"sigma_y",&s.y);R_num(v,"sigma_dx",&s.dx);R_num(v,"sigma_dy",&s.dy);R_num(v,"sigma_scale",&s.scale);R_num(v,"sigma_opacity",&s.opacity);
    R_num(v,"sigma_panel_alpha",&s.panel_alpha);R_num(v,"sigma_rounding",&s.rounding);R_num(v,"sigma_size",&s.size);R_num(v,"sigma_speed",&s.speed);
    R_key(v,"sigma_text",&s.text);R_key(v,"sigma_panel",&s.panel);R_key(v,"sigma_accent",&s.accent);R_bool(v,"sigma_background",&s.background);R_bool(v,"sigma_shadow",&s.shadow);
    R_bool(v,"sigma_animations",&s.animations);R_enum(v,"sigma_font",&s.font);
    R_num(v,"sigma_max_visible",&note_limit);R_key(v,"sigma_disabled_colour",&disabled_color);R_bool(v,"sigma_sounds",&sound_on);R_bool(v,"sigma_stacking",&sound_stack);
    R_bool(v,"sigma_custom_sounds",&sound_custom);R_num(v,"sigma_sound_volume",&sound_volume);R_num(v,"sigma_sound_delay",&sound_delay);sigma_audio_custom_settings(v);
}

extern "C" int sigma_font_id(void *ctx,unsigned face){auto *v=(NVGcontext *)ctx;const char *name=face?"sigma-medium":"sigma-light";int f=nvgFindFont(v,name);if(f<0)f=nvgCreateFontMem(v,name,face?sigma_medium:sigma_light,face?sizeof sigma_medium:sizeof sigma_light,0);if(f>=0)nvgFontFaceId(v,f);return f;}
extern "C" void sigma_font(void *ctx,unsigned face){sigma_font_id(ctx,face);}

// Sounds: queued here, played from sigma_frame_tick after the delay.
static int pending_kind=-1;static unsigned pending_count=1;static double pending_due;static float pending_volume;
extern "C" bool sigma_notification_stacking(){return sigma_notifications_style()&&sound_stack.value!=0;}
extern "C" void sigma_notification_sound(int kind){
    if(!sigma_element_enabled(SIG_NOTES)||!sound_on.value||!sigma_notifications_audible()||sound_volume.value<=0||kind<0||kind>4)return;
    if(sound_stack.value&&sound_delay.value==0){sigma_audio_play(kind,sound_volume.value*.01f);return;}
    pending_count=sound_stack.value&&pending_kind==kind?(pending_count<4?pending_count+1:4):1;pending_kind=kind;pending_due=time_now()+sound_delay.value*.001;pending_volume=sound_volume.value*.01f;
}
// Every notification tick while the style is Sigma: audio warm-up, the folder / reload buttons, the WAV choices and
// the delayed sounds.
extern "C" void sigma_frame_tick(){
    initialize();double now=time_now();
    static bool warm,custom_loaded;if(!warm){warm=true;sigma_audio_warmup();}
    if(sound_folder.value){sound_folder.value=0;sigma_audio_open_folder();}
    if(sound_reload.value||(sound_custom.value&&!custom_loaded)){sound_reload.value=0;sigma_audio_reload();custom_loaded=true;}
    if(sigma_audio_update_selection())sound_custom.value=1;if(!sound_custom.value)custom_loaded=false;
    sigma_audio_set_custom(sound_custom.value!=0);sigma_audio_set_stacking(sound_stack.value!=0);
    if(!sigma_element_enabled(SIG_NOTES)||!sound_on.value||!sigma_notifications_audible()||sound_volume.value<=0){pending_kind=-1;return;}
    if(pending_kind>=0&&now>=pending_due){int kind=pending_kind;pending_kind=-1;for(unsigned i=0;i<pending_count;i++)sigma_audio_play(kind,pending_volume);pending_count=1;}
}
// Glyphs are cached per (font, size): rasterise printable ASCII at the sizes used once, off-screen, so the first
// card never lands on a cold cache.
extern "C" void sigma_warm_fonts(void *ctx){
    static bool done;if(done)return;done=true;auto *v=(NVGcontext *)ctx;
    static const char sample[]=" !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ[]^_`abcdefghijklmnopqrstuvwxyz{|}~";
    nvgSave(v);sigma_font(v,0);sigma_font(v,1);
    nvgTextAlign(v,NVG_ALIGN_LEFT|NVG_ALIGN_TOP);
    static const float sizes[]={11,12,13,14,15,16,17,18,19,20,21,22,24,26,28,30};
    for(unsigned i=0;i<sizeof sizes/sizeof *sizes;i++){nvgFontSize(v,sizes[i]);nvgText(v,-5000,-5000,sample,nullptr);}
    nvgRestore(v);
}
