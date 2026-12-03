#include "slinky/engine.h"
#include "slinky/fabric.h"
#include "fabric_mappings.inc"
#include "fabric_parents.inc"
extern "C" int libc_strcmp(const char *,const char *);
extern "C" unsigned long long libc_strlen(const char *);
extern "C" void *libc_malloc(unsigned long long);
extern "C" void libc_free(void *);
extern "C" void slinky_logf(const char *,...);
static bool active;
static jmethodID display_size[4];
static jmethodID class_name;
static unsigned char cache_lock;
struct Cached { Cached *next; char *key,*value; };
static Cached *descriptors;
static char *copy(const char *s){unsigned long long n=libc_strlen(s);char *out=(char *)libc_malloc(n+1);if(out)__builtin_memcpy(out,s,n+1);return out;}
static const FabricClass *class_info(const char *name){
    char normalized[512];unsigned i=0;for(;name[i]&&i<511;i++)normalized[i]=name[i]=='.'?'/':name[i];normalized[i]=0;
    for(unsigned j=0;j<sizeof fabric_classes/sizeof *fabric_classes;j++){
        const FabricClass *c=&fabric_classes[j];
        if(!libc_strcmp(normalized,c->official)||!libc_strcmp(normalized,c->runtime)||(c->named[0]&&!libc_strcmp(normalized,c->named)))return c;
    }return nullptr;
}
extern "C" bool fabric_active(){return active;}
extern "C" const char *fabric_class(const char *name){if(!active||!name)return name;const FabricClass *c=class_info(name);return c?c->runtime:name;}
extern "C" bool fabric_probe(void *loader,JNIEnv *env){
    struct Loader {jobject object;jmethodID load;};Loader *lr=(Loader *)loader;
    const FabricClass *mc=class_info("ave");if(!mc)return false;
    char dotted[512];unsigned i=0;for(;mc->runtime[i]&&i<511;i++)dotted[i]=mc->runtime[i]=='/'?'.':mc->runtime[i];dotted[i]=0;
    jstring name=(*env)->NewStringUTF(env,dotted);jclass cls=(jclass)(*env)->CallObjectMethod(env,lr->object,lr->load,name);(*env)->DeleteLocalRef(env,name);
    if((*env)->ExceptionCheck(env)){(*env)->ExceptionClear(env);return false;}if(!cls)return false;
    const FabricMember *player=nullptr;for(unsigned k=0;k<sizeof fabric_members/sizeof *fabric_members;k++)if(fabric_members[k].field&&!libc_strcmp(fabric_members[k].owner,"ave")&&!libc_strcmp(fabric_members[k].name,"h")){player=&fabric_members[k];break;}
    bool found=false;
    if(player){active=true;jfieldID id=(*env)->GetFieldID(env,cls,player->runtime,fabric_descriptor(player->descriptor));found=id!=nullptr;if((*env)->ExceptionCheck(env))(*env)->ExceptionClear(env);}
    (*env)->DeleteLocalRef(env,cls);active=found;
    if(found)slinky_logf("fabric: Calamus 1.8.9 mapping detected; runtime Minecraft=%s",mc->runtime);
    return found;
}
extern "C" const char *fabric_descriptor(const char *signature){
    if(!active||!signature)return signature;
    while(__atomic_exchange_n(&cache_lock,1,__ATOMIC_ACQUIRE))__builtin_ia32_pause();
    for(Cached *p=descriptors;p;p=p->next)if(!libc_strcmp(p->key,signature)){__atomic_store_n(&cache_lock,0,__ATOMIC_RELEASE);return p->value;}
    unsigned long long len=libc_strlen(signature),out=0;
    char *result=(char *)libc_malloc(len*64+128);
    if(!result){__atomic_store_n(&cache_lock,0,__ATOMIC_RELEASE);return signature;}
    for(unsigned long long i=0;i<len;i++){
        if(signature[i]!='L'){result[out++]=signature[i];continue;}
        result[out++]='L';char name[512];unsigned n=0;i++;
        while(i<len&&signature[i]!=';'&&n<511)name[n++]=signature[i++];name[n]=0;
        const char *mapped=fabric_class(name);unsigned long long size=libc_strlen(mapped);__builtin_memcpy(result+out,mapped,size);out+=size;
        if(i<len)result[out++]=';';
    }result[out]=0;
    Cached *entry=(Cached *)libc_malloc(sizeof(Cached));
    if(entry){entry->key=copy(signature);entry->value=result;entry->next=descriptors;descriptors=entry;}
    __atomic_store_n(&cache_lock,0,__ATOMIC_RELEASE);return result;
}
static const char *lookup_member(const FabricClass *cls,const char *name,const char *sig,bool field,unsigned depth){
 if(!cls||depth>32)return name;
 for(unsigned i=0;i<sizeof fabric_members/sizeof *fabric_members;i++){
  const FabricMember *m=&fabric_members[i];
  if(m->field==field&&!libc_strcmp(m->owner,cls->official)&&!libc_strcmp(m->name,name)&&!libc_strcmp(m->descriptor,sig))return m->runtime;
 }
 for(unsigned i=0;i<sizeof fabric_parents/sizeof *fabric_parents;i++)if(!libc_strcmp(fabric_parents[i].name,cls->official)){
  const char *found=lookup_member(class_info(fabric_parents[i].parent),name,sig,field,depth+1);if(found!=name)return found;
 }
 return name;
}
extern "C" const char *fabric_member_owner(const char *owner,const char *name,const char *sig,bool field){
 if(!active||!name||name==(const char *)-1)return name;
 return lookup_member(class_info(owner),name,sig,field,0);
}
extern "C" const char *fabric_member(JNIEnv *env,jclass cls,const char *name,const char *sig,bool field){
    if(!active)return name;
    if(!class_name){jclass type=(*env)->FindClass(env,"java/lang/Class");class_name=(*env)->GetMethodID(env,type,"getName","()Ljava/lang/String;");(*env)->DeleteLocalRef(env,type);}
    jclass current=cls;
    while(current){
        jstring text=(jstring)(*env)->CallObjectMethod(env,current,class_name);const char *s=(*env)->GetStringUTFChars(env,text,nullptr);
        const char *mapped=fabric_member_owner(s,name,sig,field);(*env)->ReleaseStringUTFChars(env,text,s);(*env)->DeleteLocalRef(env,text);
        if(mapped!=name){if(current!=cls)(*env)->DeleteLocalRef(env,current);return mapped;}
        jclass parent=(*env)->GetSuperclass(env,current);if(current!=cls)(*env)->DeleteLocalRef(env,current);current=parent;
    }return name;
}
extern "C" jmethodID fabric_get_method(JNIEnv *e,jclass c,const char *n,const char *s){const char *m=fabric_member(e,c,n,s,false),*d=fabric_descriptor(s);jmethodID id=(*e)->GetMethodID(e,c,m,d);if(active&&!id)slinky_logf("fabric: method lookup failed %s -> %s %s",n,m,d);return id;}
extern "C" jmethodID fabric_get_static_method(JNIEnv *e,jclass c,const char *n,const char *s){const char *m=fabric_member(e,c,n,s,false),*d=fabric_descriptor(s);jmethodID id=(*e)->GetStaticMethodID(e,c,m,d);if(active&&!id)slinky_logf("fabric: static method lookup failed %s -> %s %s",n,m,d);return id;}
extern "C" jfieldID fabric_get_field(JNIEnv *e,jclass c,const char *n,const char *s){
 const char *d=fabric_descriptor(s);jclass current=c;jfieldID id=nullptr;
 do{
  const char *m=fabric_member(e,current,n,s,true);id=(*e)->GetFieldID(e,current,m,d);
  if(id||!active)break;
  (*e)->ExceptionClear(e);jclass parent=(*e)->GetSuperclass(e,current);if(current!=c)(*e)->DeleteLocalRef(e,current);current=parent;
 }while(current);
 if(current&&current!=c)(*e)->DeleteLocalRef(e,current);
 if(active&&!id)slinky_logf("fabric: field lookup failed %s %s",n,d);
 return id;
}
extern "C" jfieldID fabric_get_static_field(JNIEnv *e,jclass c,const char *n,const char *s){const char *m=fabric_member(e,c,n,s,true),*d=fabric_descriptor(s);jfieldID id=(*e)->GetStaticFieldID(e,c,m,d);if(active&&!id)slinky_logf("fabric: static field lookup failed %s -> %s %s",n,m,d);return id;}
extern "C" void fabric_release(){
    while(descriptors){Cached *next=descriptors->next;libc_free(descriptors->key);libc_free(descriptors->value);libc_free(descriptors);descriptors=next;}
    active=false;class_name=nullptr;for(unsigned i=0;i<4;i++)display_size[i]=nullptr;
}

extern "C" bool fabric_display_prepare(JNIEnv *env,jclass cls){
 const char *names[]={"getWidth","getHeight","getFramebufferWidth","getFramebufferHeight"};
 for(unsigned i=0;i<4;i++){
  display_size[i]=(*env)->GetStaticMethodID(env,cls,names[i],"()I");
  if(!display_size[i]){(*env)->ExceptionClear(env);if(i<2)return false;display_size[i]=display_size[i-2];}
 }
 return true;
}
extern "C" jint fabric_display_size(JNIEnv *env,jclass cls,bool height,bool framebuffer){
 return (*env)->CallStaticIntMethod(env,cls,display_size[(height?1:0)+(framebuffer?2:0)]);
}
