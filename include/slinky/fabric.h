#pragma once
#include "slinky/jnienv.h"
extern "C" bool fabric_probe(void *,JNIEnv *);
extern "C" bool fabric_active();
extern "C" const char *fabric_class(const char *);
extern "C" const char *fabric_descriptor(const char *);
extern "C" const char *fabric_member(JNIEnv *,jclass,const char *,const char *,bool);
extern "C" const char *fabric_member_owner(const char *,const char *,const char *,bool);
extern "C" jmethodID fabric_get_method(JNIEnv *,jclass,const char *,const char *);
extern "C" jmethodID fabric_get_static_method(JNIEnv *,jclass,const char *,const char *);
extern "C" jfieldID fabric_get_field(JNIEnv *,jclass,const char *,const char *);
extern "C" jfieldID fabric_get_static_field(JNIEnv *,jclass,const char *,const char *);
extern "C" void fabric_release();

extern "C" bool fabric_display_prepare(JNIEnv *,jclass);
extern "C" jint fabric_display_size(JNIEnv *,jclass,bool,bool);
