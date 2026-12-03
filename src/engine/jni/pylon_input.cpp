#include "slinky/engine.h"
#include "slinky/jids.h"
#include "slinky/fabric.h"
#include "pylon_input_bytes.inc"
extern "C" int get_java_vm(void **);
extern "C" void slinky_logf(const char *,...);
extern "C" unsigned char *java_natives_world_key_state_table_one_byte;
static jclass bridge;
static jmethodID post,release;
static void ***vm;
static bool ready;
static unsigned sent;
extern "C" void pylon_input_prepare(Jvm *jvm){
 if(!fabric_active())return;
 JNIEnv *env=jvm->env;jobject loader=(jobject)jvm->ids->gameClassLoader;
 jstring name=(*env)->NewStringUTF(env,"local.slinky.input.PylonMouseBridge");
 jclass cls=(jclass)(*env)->CallObjectMethod(env,loader,(jmethodID)jvm->ids->gameClassLoaderLoadClass,name);(*env)->DeleteLocalRef(env,name);
 if((*env)->ExceptionCheck(env))(*env)->ExceptionClear(env);
 if(!cls)cls=(*env)->DefineClass(env,"local/slinky/input/PylonMouseBridge",loader,(const jbyte *)pylon_input_bytes,sizeof pylon_input_bytes);
 if(!cls){(*env)->ExceptionClear(env);slinky_logf("pylon-input: helper unavailable");return;}
 jmethodID install=(*env)->GetStaticMethodID(env,cls,"install","()Z");
 post=(*env)->GetStaticMethodID(env,cls,"post","(IZ)V");release=(*env)->GetStaticMethodID(env,cls,"release","()V");
 if(install&&post&&release&&!(*env)->ExceptionCheck(env)&&!get_java_vm((void **)&vm))ready=(*env)->CallStaticBooleanMethod(env,cls,install)!=0;
 if((*env)->ExceptionCheck(env)){(*env)->ExceptionDescribe(env);(*env)->ExceptionClear(env);ready=false;}
 if(ready)bridge=(jclass)(*env)->NewGlobalRef(env,cls);
 (*env)->DeleteLocalRef(env,cls);slinky_logf("pylon-input: SDL queue adapter ready=%d",ready);
}
extern "C" bool pylon_input_active(){return ready;}
extern "C" bool pylon_input_post(bool left,bool down){
 if(!ready||!vm)return false;
 JNIEnv *env=nullptr;
 if(((int (*)(void *,void **,int))(*vm)[6])(vm,(void **)&env,0x10008)||!env)return false;
 if((*env)->ExceptionCheck(env))return false;
 (*env)->CallStaticVoidMethod(env,bridge,post,left?0:1,(int)down);
 if((*env)->ExceptionCheck(env)){(*env)->ExceptionDescribe(env);(*env)->ExceptionClear(env);slinky_logf("pylon-input: event delivery failed");return false;}
 if(sent++<4)slinky_logf("pylon-input: queued button=%d down=%d",left?0:1,down);
 return true;
}
extern "C" void pylon_input_restore(){
 if(!ready)return;
 unsigned char *keys=java_natives_world_key_state_table_one_byte;if(!keys)return;
 for(unsigned i=1;i<=2;i++)if(keys[i]&2)pylon_input_post(i==1,((keys[i]&1)^((keys[i]>>1)&1))!=0);
}
extern "C" void pylon_input_release(JNIEnv *env){
 ready=false;
 if(bridge){(*env)->CallStaticVoidMethod(env,bridge,release);if((*env)->ExceptionCheck(env))(*env)->ExceptionClear(env);(*env)->DeleteGlobalRef(env,bridge);}
 bridge=nullptr;post=nullptr;release=nullptr;vm=nullptr;sent=0;
}
