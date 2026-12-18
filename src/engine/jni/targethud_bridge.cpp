#include "slinky/fabric.h"
#include "slinky/engine.h"
#include "slinky/jids.h"
#include "targethud_bytes.inc"
extern "C" void slinky_logf(const char *,...);
extern "C" void myau_hud_attach(JNIEnv *env,jclass type);
extern "C" void myau_hud_detach(JNIEnv *env);
extern "C" void raven_target_hud_attach(JNIEnv *env,jclass type);
extern "C" void raven_click_gui_attach(JNIEnv *env,jclass type);
extern "C" void raven_click_gui_detach(JNIEnv *env);
extern "C" void bed_plates_attach(JNIEnv *env,jclass type);
extern "C" void bed_plates_detach(JNIEnv *env);
extern "C" void raven_overlay_attach(JNIEnv *env,jclass type);
extern "C" void raven_overlay_detach(JNIEnv *env);
extern "C" void raven_player_esp_attach(JNIEnv *env,jclass type);
extern "C" void raven_player_esp_detach(JNIEnv *env);
extern "C" void raven_target_hud_detach(JNIEnv *env);
extern "C" void raven_target_hud_render(Jvm *jvm,jobject minecraft);
extern "C" void raven_target_hud_packet(JNIEnv *env,jobject packet);
static jclass bridge;
static jmethodID configure;
static jmethodID render,attack;
static jmethodID failure;
static bool failure_logged;
static unsigned render_frames;
static float previous[7];
static bool configured;
// A child of the game's class loader, new for every injection. Classes cannot be redefined
// within one loader, so sharing the game's would keep helpers from an earlier injection.
static jobject new_helper_loader(JNIEnv *env,jobject parent){
    jclass url=(*env)->FindClass(env,"java/net/URL");
    jclass type=url?(*env)->FindClass(env,"java/net/URLClassLoader"):nullptr;
    jmethodID init=type?(*env)->GetMethodID(env,type,"<init>","([Ljava/net/URL;Ljava/lang/ClassLoader;)V"):nullptr;
    jobjectArray none=init?(*env)->NewObjectArray(env,0,url,nullptr):nullptr;
    jobject loader=none?(*env)->NewObject(env,type,init,none,parent):nullptr;
    if((*env)->ExceptionCheck(env)){(*env)->ExceptionClear(env);loader=nullptr;}
    if(none)(*env)->DeleteLocalRef(env,none);
    if(type)(*env)->DeleteLocalRef(env,type);
    if(url)(*env)->DeleteLocalRef(env,url);
    return loader;
}
extern "C" int targethud_install(Jvm *jvm){
    if(bridge)return 0;
    if(jvm->ids->variant!=1)return 0;
    slinky_logf("targethud: initializing mapping mode=%d",jvm->ids->names);
    JNIEnv *env=jvm->env;
    jobject loader=new_helper_loader(env,(jobject)jvm->ids->gameClassLoader);
    if(!loader){slinky_logf("targethud: failed to create the helper class loader");return 0x7d0;}
    jclass list=nullptr,raven=nullptr,click=nullptr,plates=nullptr,overlay=nullptr,esp=nullptr;
    for(unsigned i=0;i<sizeof hud_classes/sizeof *hud_classes;i++){
        jclass local=(*env)->DefineClass(env,hud_classes[i].name,loader,(const jbyte *)hud_classes[i].bytes,hud_classes[i].length);
        if(!local){
            (*env)->ExceptionClear(env);slinky_logf("targethud: failed to define %s",hud_classes[i].name);
            if(list)(*env)->DeleteLocalRef(env,list);
            if(raven)(*env)->DeleteLocalRef(env,raven);
            if(click)(*env)->DeleteLocalRef(env,click);
            if(plates)(*env)->DeleteLocalRef(env,plates);
            if(overlay)(*env)->DeleteLocalRef(env,overlay);
            if(esp)(*env)->DeleteLocalRef(env,esp);
            if(bridge){(*env)->DeleteGlobalRef(env,bridge);bridge=nullptr;}
            (*env)->DeleteLocalRef(env,loader);return 0x7d0;
        }
        if(hud_classes[i].bytes==hud_MyauTargetHud)bridge=(jclass)(*env)->NewGlobalRef(env,local);
        if(hud_classes[i].bytes==hud_MyauHud)list=local;
        else if(hud_classes[i].bytes==hud_RavenTargetHud)raven=local;
        else if(hud_classes[i].bytes==hud_RavenClickGui)click=local;
        else if(hud_classes[i].bytes==hud_RavenBedPlates)plates=local;
        else if(hud_classes[i].bytes==hud_RavenHud)overlay=local;
        else if(hud_classes[i].bytes==hud_RavenPlayerEsp)esp=local;
        else (*env)->DeleteLocalRef(env,local);
    }
    (*env)->DeleteLocalRef(env,loader);
    // Looking up a method runs the class's static initializer, which needs the nested
    // classes. Those come later in hud_classes, so attach only once all are defined.
    if(list){myau_hud_attach(env,list);(*env)->DeleteLocalRef(env,list);}
    if(raven){raven_target_hud_attach(env,raven);(*env)->DeleteLocalRef(env,raven);}
    if(click){raven_click_gui_attach(env,click);(*env)->DeleteLocalRef(env,click);}
    if(plates){bed_plates_attach(env,plates);(*env)->DeleteLocalRef(env,plates);}
    if(overlay){raven_overlay_attach(env,overlay);(*env)->DeleteLocalRef(env,overlay);}
    if(esp){raven_player_esp_attach(env,esp);(*env)->DeleteLocalRef(env,esp);}
    configure=fabric_get_static_method(env,bridge,"configure","(IIIFFFF)V");
    render=fabric_get_static_method(env,bridge,"drawOverlay","(Ljava/lang/Object;)V");
    attack=fabric_get_static_method(env,bridge,"attackPacket","(Ljava/lang/Object;)V");
    failure=fabric_get_static_method(env,bridge,"failure","()Ljava/lang/String;");
    jmethodID install=fabric_get_static_method(env,bridge,"install","()V");
    if(install)(*env)->CallStaticVoidMethod(env,bridge,install);
    if(!configure||!render||!attack||!install||(*env)->ExceptionCheck(env)){
        (*env)->ExceptionDescribe(env);(*env)->ExceptionClear(env);
        (*env)->DeleteGlobalRef(env,bridge);bridge=nullptr;configure=nullptr;return 0x7d0;
    }
    configured=false;failure_logged=false;render_frames=0;slinky_logf("targethud: OpenMyau native overlay ready (no Forge dependency)");return 0;
}
extern "C" void targethud_configure_java(JNIEnv *env,int flags,int x,int y,float ox,float oy,float scale,float alpha){
    if(!bridge||!configure||!env||(*env)->ExceptionCheck(env))return;
    float values[]={(float)flags,(float)x,(float)y,ox,oy,scale,alpha};
    bool changed=!configured;for(int i=0;i<7;i++)if(values[i]!=previous[i])changed=true;
    if(!changed)return;
    (*env)->CallStaticVoidMethod(env,bridge,configure,flags,x,y,ox,oy,scale,alpha);
    if((*env)->ExceptionCheck(env)){(*env)->ExceptionClear(env);return;}
    for(int i=0;i<7;i++)previous[i]=values[i];configured=true;
    slinky_logf("targethud: enabled=%d preview=%d",(flags&1)!=0,(flags&64)!=0);
}
extern "C" void targethud_remove(JNIEnv *env){
    if(env){myau_hud_detach(env);raven_target_hud_detach(env);raven_click_gui_detach(env);bed_plates_detach(env);raven_overlay_detach(env);raven_player_esp_detach(env);}
    if(!bridge||!env)return;
    jmethodID uninstall=fabric_get_static_method(env,bridge,"uninstall","()V");
    if(uninstall)(*env)->CallStaticVoidMethod(env,bridge,uninstall);
    if((*env)->ExceptionCheck(env))(*env)->ExceptionClear(env);
    (*env)->DeleteGlobalRef(env,bridge);bridge=nullptr;configure=nullptr;render=nullptr;attack=nullptr;configured=false;
}
extern "C" void targethud_render(Jvm *jvm,jobject minecraft){
    if(jvm)raven_target_hud_render(jvm,minecraft);
    if(!bridge||!render||!configured||previous[0]==0||!jvm)return;
    JNIEnv *env=jvm->env;
    if((*env)->ExceptionCheck(env))return;
    (*env)->CallStaticVoidMethod(env,bridge,render,minecraft);
    if((*env)->ExceptionCheck(env)){(*env)->ExceptionClear(env);slinky_logf("targethud: native render call failed");return;}
    if(failure&&!failure_logged&&++render_frames%120==0){
        jstring error=(jstring)(*env)->CallStaticObjectMethod(env,bridge,failure);
        if((*env)->ExceptionCheck(env)){(*env)->ExceptionClear(env);return;}
        if(error){
            const char *message=(*env)->GetStringUTFChars(env,error,nullptr);
            if(message){slinky_logf("targethud: renderer error: %s",message);(*env)->ReleaseStringUTFChars(env,error,message);failure_logged=true;}
            (*env)->DeleteLocalRef(env,error);
        }
    }
}
extern "C" void targethud_packet(Jvm *jvm,jobject packet){
    if(!bridge||!attack||!jvm||!jvm->ids->C02PacketUseEntity)return;
    JNIEnv *env=jvm->env;
    if((*env)->ExceptionCheck(env)||!(*env)->IsInstanceOf(env,packet,jvm->ids->C02PacketUseEntity))return;
    raven_target_hud_packet(env,packet);
    (*env)->CallStaticVoidMethod(env,bridge,attack,packet);
    if((*env)->ExceptionCheck(env))(*env)->ExceptionClear(env);
}
