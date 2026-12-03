#include "slinky/engine.h"
#include "slinky/jids.h"
#include "slinky/fabric.h"
#include "camera_hooks_bytes.inc"
extern "C" void slinky_logf(const char *,...);
extern "C" void *libc_malloc(unsigned long long);
static jclass helper;static jmethodID transform;static const char *method;
extern "C" int camera_hooks_prepare(Jvm *jvm){
 if(!fabric_active())return 0;
 JNIEnv *env=jvm->env;jobject loader=(jobject)jvm->ids->gameClassLoader;
 jstring text=(*env)->NewStringUTF(env,"local.slinky.camera.CameraHooks");jclass cls=(jclass)(*env)->CallObjectMethod(env,loader,(jmethodID)jvm->ids->gameClassLoaderLoadClass,text);(*env)->DeleteLocalRef(env,text);
 if((*env)->ExceptionCheck(env))(*env)->ExceptionClear(env);
 if(!cls)cls=(*env)->DefineClass(env,"local/slinky/camera/CameraHooks",loader,(const jbyte *)camera_hooks_bytes,sizeof camera_hooks_bytes);
 if(cls)transform=(*env)->GetStaticMethodID(env,cls,"transform","([BLjava/lang/String;)[B");
 if(!cls||!transform||(*env)->ExceptionCheck(env)){(*env)->ExceptionDescribe(env);(*env)->ExceptionClear(env);if(cls)(*env)->DeleteLocalRef(env,cls);return 2000;}
 helper=(jclass)(*env)->NewGlobalRef(env,cls);(*env)->DeleteLocalRef(env,cls);
 method=fabric_member_owner("bfk","a","(FJ)V",false);return 0;
}
extern "C" int camera_hooks_transform(JNIEnv *env,const unsigned char *bytes,int length,unsigned char **output,int *size){
 if(!helper)return 0;
 jbyteArray input=(*env)->NewByteArray(env,length);jstring name=(*env)->NewStringUTF(env,method);
 if(!input||!name){if(input)(*env)->DeleteLocalRef(env,input);if(name)(*env)->DeleteLocalRef(env,name);(*env)->ExceptionClear(env);return 2000;}
 (*env)->SetByteArrayRegion(env,input,0,length,(const jbyte *)bytes);
 jbyteArray result=(jbyteArray)(*env)->CallStaticObjectMethod(env,helper,transform,input,name);(*env)->DeleteLocalRef(env,input);(*env)->DeleteLocalRef(env,name);
 if(!result||(*env)->ExceptionCheck(env)){(*env)->ExceptionDescribe(env);(*env)->ExceptionClear(env);if(result)(*env)->DeleteLocalRef(env,result);return 2000;}
 int n=(*env)->GetArrayLength(env,result);unsigned char *buf=(unsigned char *)libc_malloc(n);
 if(buf)(*env)->GetByteArrayRegion(env,result,0,n,(jbyte *)buf);(*env)->DeleteLocalRef(env,result);
 if(!buf)return 1005;*output=buf;*size=n;slinky_logf("camera: frame-entry refresh installed (%s)",method);return 0;
}
extern "C" void camera_hooks_release(JNIEnv *env){if(helper)(*env)->DeleteGlobalRef(env,helper);helper=nullptr;transform=nullptr;method=nullptr;}
