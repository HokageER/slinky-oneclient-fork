// Myau-style Target HUD settings. Rendering is ported from OpenMyau's GPLv3 sources.
#include "slinky/engine.h"
#include "slinky/jids.h"
struct HudBool { void *reserved[2]; const char *label; unsigned char value,saved,padding[6]; };
struct HudSlider { void *reserved[2]; const char *label,*format; float step,scale,min,max,value,saved; };
struct HudChoice { void *reserved[3]; const char *label; unsigned count,padding; const char **names; unsigned value,saved; unsigned char optional,tail[7]; };
struct Slot { void (*handler)(void *); void *reserved; };
struct Descriptor {
    const char *name,*description; unsigned category; unsigned char enabled,padding[3]; unsigned flags,key;
    char reserved[0x28]; Slot events[27]; void (*gui)(void *,void *); void (*settings)(void *); void (*suffix)(char *);
};
static_assert(sizeof(Descriptor)==0x210,"module descriptor");
static const char *x_names[]={"Left","Middle","Right"},*y_names[]={"Top","Middle","Bottom"};
static HudChoice anchor_x={{},"Position X",3,0,x_names,1,1,0,{}},anchor_y={{},"Position Y",3,0,y_names,1,1,0,{}};
static HudSlider offset_x={{},"Offset X","%.0fpx",1,1,-255,255,0,0};
static HudSlider offset_y={{},"Offset Y","%.0fpx",1,1,-255,255,40,40};
static HudSlider scale={{},"Scale","%.2fx",.05f,1,.5f,1.5f,1,1};
static HudSlider background={{},"Background","%.0f%%",1,1,0,100,25,25};
static HudBool head={{},"Player head",1,1,{}},indicator={{},"W/L/D indicator",1,1,{}},outline={{},"Outline",0,0,{}};
static HudBool animations={{},"Health animation",1,1,{}},shadow={{},"Text shadow",1,1,{}},preview={{},"Preview in chat",0,0,{}};
static void gui(void *gui,void *window){
    W_label(gui,window,"OpenMyau TargetHUD - last attacked target");
    W_enumw(window,gui,&anchor_x);W_enumw(window,gui,&anchor_y);
    W_slider(window,gui,&offset_x);W_slider(window,gui,&offset_y);W_slider(window,gui,&scale);W_slider(window,gui,&background);
    W_bool(window,gui,&head);W_bool(window,gui,&indicator);W_bool(window,gui,&outline);
    W_bool(window,gui,&animations);W_bool(window,gui,&shadow);W_bool(window,gui,&preview);
}
static void settings(void *visitor){
    R_enum(visitor,"position_x",&anchor_x);R_enum(visitor,"position_y",&anchor_y);
    R_num(visitor,"offset_x",&offset_x);R_num(visitor,"offset_y",&offset_y);R_num(visitor,"scale",&scale);R_num(visitor,"background",&background);
    R_bool(visitor,"head",&head);R_bool(visitor,"indicator",&indicator);R_bool(visitor,"outline",&outline);
    R_bool(visitor,"animations",&animations);R_bool(visitor,"shadow",&shadow);R_bool(visitor,"chat_preview",&preview);
}
static Descriptor descriptor={"Target HUD","OpenMyau target HUD: head, health and W/L/D comparison.",2,0,{},4,0,{}, {},gui,settings,nullptr};
extern "C" void *targethud_descriptor(){return &descriptor;}
extern "C" void targethud_configure_java(JNIEnv *,int,int,int,float,float,float,float);
extern "C" void targethud_sync(Jvm *jvm){
    if(!jvm)return;
    int flags=descriptor.enabled?(1|(head.value?2:0)|(indicator.value?4:0)|(outline.value?8:0)|(animations.value?16:0)|(shadow.value?32:0)|(preview.value?64:0)):0;
    targethud_configure_java(jvm->env,flags,anchor_x.value,anchor_y.value,offset_x.value,offset_y.value,scale.value,background.value);
}
