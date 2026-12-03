#include "slinky/fabric.h"
#include "slinky/engine.h"
#include "slinky/jids.h"
#include "targethud_bytes.inc"
extern "C" void slinky_logf(const char *,...);
static jclass bridge;
static jmethodID configure;
static jmethodID render,attack;
static jmethodID failure;
static bool failure_logged;
static unsigned render_frames;
static float previous[7];
static bool configured;
extern "C" int targethud_install(Jvm *jvm){
    if(bridge)return 0;
    if(jvm->ids->variant!=1)return 0;
    slinky_logf("targethud: initializing mapping mode=%d",jvm->ids->names);
    JNIEnv *env=jvm->env;jobject loader=(jobject)jvm->ids->gameClassLoader;
    jmethodID load=(jmethodID)jvm->ids->gameClassLoaderLoadClass;
    for(unsigned i=0;i<sizeof hud_classes/sizeof *hud_classes;i++){
        // loadClass accepts slash names in LaunchClassLoader, but use dotted names
        // for reloads after uninject; DefineClass uses JVM internal names.
        char dotted[128];unsigned n=0;for(;hud_classes[i].name[n]&&n<127;n++)dotted[n]=hud_classes[i].name[n]=='/'?'.':hud_classes[i].name[n];dotted[n]=0;
        jstring name=(*env)->NewStringUTF(env,dotted);
        jclass local=(jclass)(*env)->CallObjectMethod(env,loader,load,name);(*env)->DeleteLocalRef(env,name);
        if((*env)->ExceptionCheck(env))(*env)->ExceptionClear(env);
        if(!local)local=(*env)->DefineClass(env,hud_classes[i].name,loader,(const jbyte *)hud_classes[i].bytes,hud_classes[i].length);
        if(!local){(*env)->ExceptionClear(env);slinky_logf("targethud: failed to define %s",hud_classes[i].name);return 0x7d0;}
        if(i+1==sizeof hud_classes/sizeof *hud_classes)bridge=(jclass)(*env)->NewGlobalRef(env,local);
        (*env)->DeleteLocalRef(env,local);
    }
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
    if(!bridge||!env)return;
    jmethodID uninstall=fabric_get_static_method(env,bridge,"uninstall","()V");
    if(uninstall)(*env)->CallStaticVoidMethod(env,bridge,uninstall);
    if((*env)->ExceptionCheck(env))(*env)->ExceptionClear(env);
    (*env)->DeleteGlobalRef(env,bridge);bridge=nullptr;configure=nullptr;render=nullptr;attack=nullptr;configured=false;
}
extern "C" void targethud_render(Jvm *jvm,jobject minecraft){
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
    (*env)->CallStaticVoidMethod(env,bridge,attack,packet);
    if((*env)->ExceptionCheck(env))(*env)->ExceptionClear(env);
}
