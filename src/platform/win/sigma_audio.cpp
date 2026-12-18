#include "slinky/win32.h"
#include "slinky/sigma.h"
struct AudioClip {const unsigned char *data;unsigned bytes,samples;};
#include "sigma_audio.inc"
static const unsigned max_samples=44100;       // built-in ADPCM cues: 22050 Hz mono
static const unsigned max_custom_shorts=524288; // custom WAVs: native PCM, <= 1 MiB
static unsigned u16(const unsigned char *p){return p[0]|(unsigned)p[1]<<8;}
static unsigned u32(const unsigned char *p){return u16(p)|u16(p+2)<<16;}
static bool tag(const unsigned char *p,const char *s){for(int i=0;i<4;i++)if(p[i]!=(unsigned char)s[i])return false;return true;}
// Decode the data chunk as native PCM (16-bit interleaved, 8-bit widened).
// No resampling: playback opens the output device with the file's own format.
static unsigned decode_wav(const unsigned char *f,unsigned bytes,short *out,unsigned *channels_out=nullptr,unsigned *rate_out=nullptr){
    if(bytes<12||!tag(f,"RIFF")||!tag(f+8,"WAVE"))return 0;
    unsigned size=u32(f+4);if(size<4||size>bytes-8)return 0;bytes=size+8;
    unsigned channels=0,rate=0,bits=0,align=0,count=0;const unsigned char *data=nullptr;
    for(unsigned pos=12;pos+8<=bytes;){
        unsigned n=u32(f+pos+4),start=pos+8;if(n>bytes-start)return 0;
        if(tag(f+pos,"fmt ")){if(n<16||u16(f+start)!=1)return 0;channels=u16(f+start+2);rate=u32(f+start+4);align=u16(f+start+12);bits=u16(f+start+14);}
        else if(tag(f+pos,"data")){data=f+start;count=n;}
        if(n==bytes-start)break;pos=start+n+(n&1);
    }
    if(!data||(channels!=1&&channels!=2)||(bits!=8&&bits!=16)||rate<1000||rate>384000||align!=channels*(bits/8)||count%align)return 0;
    unsigned frames=count/align;if(!frames||frames>(unsigned long long)rate*5)return 0;
    unsigned shorts=frames*channels;if(shorts>max_custom_shorts)return 0;
    for(unsigned i=0;i<shorts;i++){
        const unsigned char *p=data+i*(bits/8);
        out[i]=bits==16?(short)u16(p):(short)(((int)*p-128)*256);
    }
    if(channels_out)*channels_out=channels;
    if(rate_out)*rate_out=rate;
    return shorts;
}
static short custom_pcm[5][max_custom_shorts];static unsigned custom_samples[5],custom_channels[5],custom_rate[5];
static bool use_custom,stacking;
static bool same(const char *a,const char *b){while(*a&&*a==*b){a++;b++;}return *a==*b;}
static void copy(char *dst,const char *src){unsigned i=0;for(;i<779&&src[i];i++)dst[i]=src[i];dst[i]=0;}
static bool sound_folder(wchar_t *path){
    auto *home=_wgetenv(L"USERPROFILE");if(!home)return false;unsigned n=0;while(home[n]){if(n>900)return false;path[n]=home[n];n++;}
    static const wchar_t *suffixes[]={L"\\.slinky",L"\\sounds"};for(auto *suffix:suffixes){for(unsigned i=0;suffix[i];i++)path[n++]=suffix[i];path[n]=0;CreateDirectoryW(path,nullptr);}return true;
}
struct SoundChoice {void *reserved[3];const char *label;unsigned count,pad;const char **names;unsigned value,saved;unsigned char optional,tail[7];};
static char filenames[33][780];static const char *options[33];static SoundChoice choices[5];
static unsigned applied[5];static bool ready;
static const char *labels[]={"Profile sound","Info sound","Error sound","Enable sound","Disable sound"};
static const char *keys[]={"profile_sound_file","info_sound_file","error_sound_file","enable_sound_file","disable_sound_file"};
static const wchar_t *legacy[]={L"switch.wav",L"pop.wav",L"error.wav",L"activate.wav",L"deactivate.wav"};
static const char *status[5];
static void init_choices(){if(ready)return;ready=true;copy(filenames[0],"Automatic (event filename)");options[0]=filenames[0];for(int i=0;i<5;i++){choices[i]={{},labels[i],1,0,options,0,0,0,{}};applied[i]=~0u;status[i]="Not loaded";}}
static void load_selected(){
    wchar_t path[1024];if(!sound_folder(path))return;unsigned base=0;while(path[base])base++;static unsigned char file[1024*1024];
    for(unsigned kind=0;kind<5;kind++){
        auto &c=choices[kind];if(c.value>=c.count)c.value=0;custom_samples[kind]=0;custom_channels[kind]=0;custom_rate[kind]=0;applied[kind]=c.value;
        unsigned n=base;path[n++]=L'\\';
        if(c.value){if(!MultiByteToWideChar(65001,0,options[c.value],-1,path+n,1024-n)){status[kind]="Invalid filename";continue;}}
        else {for(unsigned i=0;legacy[kind][i];i++)path[n++]=legacy[kind][i];path[n]=0;}
        status[kind]="File missing: using Sigma sound";HANDLE h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE)continue;
        DWORD bytes=GetFileSize(h,nullptr),read=0;status[kind]="Cannot read WAV";
        if(bytes>sizeof file)status[kind]="File exceeds 1 MiB";
        else if(bytes>=12&&ReadFile(h,file,bytes,&read,nullptr)&&read==bytes){custom_samples[kind]=decode_wav(file,bytes,custom_pcm[kind],&custom_channels[kind],&custom_rate[kind]);status[kind]=custom_samples[kind]?"Loaded":"Unsupported WAV (PCM 8/16-bit, 1-384 kHz, <=5 sec)";}
        CloseHandle(h);
    }
}
extern "C" void sigma_audio_reload(){
    init_choices();char old[5][780],saved[5][780];for(int i=0;i<5;i++){auto &c=choices[i];copy(old[i],options[c.value<c.count?c.value:0]);copy(saved[i],options[c.saved<c.count?c.saved:0]);}
    unsigned count=1;wchar_t path[1024];
    if(sound_folder(path)){
        unsigned n=0;while(path[n])n++;auto *suffix=L"\\*.wav";for(unsigned i=0;suffix[i];i++)path[n++]=suffix[i];path[n]=0;
        WIN32_FIND_DATAW entry;HANDLE find=FindFirstFileW(path,&entry);
        if(find!=INVALID_HANDLE){do{if(entry.attributes&FILE_ATTRIBUTE_DIRECTORY)continue;if(count>=33)break;if(WideCharToMultiByte(65001,0,entry.name,-1,filenames[count],780,nullptr,nullptr)){options[count]=filenames[count];count++;}}while(FindNextFileW(find,&entry));FindClose(find);}
    }
    for(int i=0;i<5;i++){auto &c=choices[i];c.count=count;c.value=c.saved=0;for(unsigned j=1;j<count;j++){if(same(old[i],options[j]))c.value=j;if(same(saved[i],options[j]))c.saved=j;}}
    load_selected();
}
extern "C" bool sigma_audio_update_selection(){init_choices();bool changed=false,custom=false;for(int i=0;i<5;i++)if(applied[i]!=choices[i].value){changed=true;if(choices[i].value)custom=true;}if(changed)load_selected();return changed&&custom;}
extern "C" void sigma_audio_custom_gui(void *g,void *w){init_choices();for(int i=0;i<5;i++){W_enumw(w,g,&choices[i]);W_label(g,w,status[i]);}}
extern "C" void sigma_audio_custom_settings(void *v){if(!ready)sigma_audio_reload();for(int i=0;i<5;i++)R_enum(v,keys[i],&choices[i]);}
extern "C" unsigned sigma_audio_custom_count(){unsigned n=0;for(auto size:custom_samples)if(size)n++;return n;}
extern "C" void sigma_audio_open_folder(){wchar_t path[1024];if(sound_folder(path))ShellExecuteW(nullptr,L"open",path,nullptr,nullptr,SW_SHOWNORMAL);}
extern "C" void sigma_audio_set_custom(bool value){use_custom=value;}
extern "C" void sigma_audio_set_stacking(bool value){stacking=value;}
static void decode_adpcm(AudioClip clip,short *out,float volume){
    static const int steps[]={7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767};
    static const int indices[]={-1,-1,-1,-1,2,4,6,8};int value=0,index=0;
    for(unsigned i=0;i<clip.samples;i++){unsigned code=(i&1)?clip.data[i/2]&15:clip.data[i/2]>>4;int step=steps[index],delta=step>>3;if(code&4)delta+=step;if(code&2)delta+=step>>1;if(code&1)delta+=step>>2;value+=(code&8)?-delta:delta;if(value>32767)value=32767;if(value<-32768)value=-32768;index+=indices[code&7];if(index<0)index=0;if(index>88)index=88;out[i]=(short)(value*volume);}
}
// Linear-interpolation fallback used only when the device refuses the file's
// own format: resample to 44100 Hz keeping the channel layout (pitch intact).
static unsigned resample_into(const short *src,unsigned frames,unsigned channels,unsigned rate,short *dst,float volume){
    if(rate==44100u){for(unsigned i=0;i<frames*channels;i++)dst[i]=(short)(src[i]*volume);return frames*channels;}
    unsigned out=(unsigned)((unsigned long long)frames*44100/rate);if(!out)return 0;
    unsigned long long step=((unsigned long long)rate<<32)/44100,pos=0;
    for(unsigned j=0;j<out;j++){
        unsigned idx=(unsigned)(pos>>32),frac=(unsigned)pos;if(idx>=frames)idx=frames-1;unsigned idx1=idx+1<frames?idx+1:idx;
        for(unsigned c=0;c<channels;c++){long a=src[idx*channels+c],b=src[idx1*channels+c];long v=(long)(((long long)a*(0x100000000ll-frac)+(long long)b*frac)>>32);v=(long)(v*volume);if(v>32767)v=32767;if(v<-32768)v=-32768;dst[j*channels+c]=(short)v;}
        pos+=step;
    }
    return out*channels;
}
#pragma pack(push,1)
struct AudioFormat {unsigned short tag,channels;unsigned rate,bytes_per_second;unsigned short align,bits,extra;};
#pragma pack(pop)
struct AudioHeader {char *data;unsigned bytes,recorded;ULONG_PTR user;unsigned flags,loops;AudioHeader *next;ULONG_PTR reserved;};
static_assert(sizeof(AudioHeader)==48&&sizeof(AudioFormat)==18,"WinMM ABI");
using Open=unsigned(WINAPI *)(HANDLE *,unsigned,const AudioFormat *,ULONG_PTR,ULONG_PTR,unsigned);
using HeaderCall=unsigned(WINAPI *)(HANDLE,AudioHeader *,unsigned);
using DeviceCall=unsigned(WINAPI *)(HANDLE);
static Open audio_open;static HeaderCall audio_prepare,audio_write,audio_unprepare;static DeviceCall audio_reset,audio_close;
struct Voice {HANDLE device;AudioHeader header;short pcm[max_custom_shorts];bool prepared;unsigned fmt_channels,fmt_rate;};static Voice voices[4];static unsigned next_voice;
static bool load_audio(){
    if(audio_open)return true;static HMODULE library;if(!library){
        using SystemDir=unsigned(WINAPI *)(wchar_t *,unsigned);using LoadWide=HMODULE(WINAPI *)(const wchar_t *);
        auto kernel=GetModuleHandleA("kernel32.dll");auto directory=(SystemDir)GetProcAddress(kernel,"GetSystemDirectoryW");auto load=(LoadWide)GetProcAddress(kernel,"LoadLibraryW");
        if(!directory||!load)return false;wchar_t path[1024];unsigned n=directory(path,1024);if(!n||n>1000)return false;
        const wchar_t *suffix=L"\\winmm.dll";for(unsigned i=0;;i++){path[n+i]=suffix[i];if(!suffix[i])break;}library=load(path);
    }if(!library)return false;
    auto open=(Open)GetProcAddress(library,"waveOutOpen");audio_prepare=(HeaderCall)GetProcAddress(library,"waveOutPrepareHeader");audio_write=(HeaderCall)GetProcAddress(library,"waveOutWrite");audio_unprepare=(HeaderCall)GetProcAddress(library,"waveOutUnprepareHeader");audio_reset=(DeviceCall)GetProcAddress(library,"waveOutReset");audio_close=(DeviceCall)GetProcAddress(library,"waveOutClose");
    if(!open||!audio_prepare||!audio_write||!audio_unprepare||!audio_reset||!audio_close)return false;audio_open=open;return true;
}
static bool release_voice(Voice &v);
// Open (or reopen) the voice for `channels`/`rate`, 16-bit PCM.
static bool open_voice(Voice &v,unsigned channels,unsigned rate){
    if(v.device&&v.fmt_channels==channels&&v.fmt_rate==rate)return true;
    if(v.device){if(!release_voice(v))return false;audio_close(v.device);v.device=nullptr;}
    if(!load_audio())return false;AudioFormat fmt={1,(unsigned short)channels,rate,rate*channels*2,(unsigned short)(channels*2),16,0};
    if(audio_open(&v.device,~0u,&fmt,0,0,0)){v.device=nullptr;return false;}v.fmt_channels=channels;v.fmt_rate=rate;return true;
}
static bool release_voice(Voice &v){if(!v.prepared)return true;if(!(v.header.flags&1)&&audio_reset(v.device))return false;if(audio_unprepare(v.device,&v.header,sizeof v.header))return false;v.prepared=false;return true;}
extern "C" void sigma_audio_warmup(){open_voice(voices[0],1,22050);}
extern "C" void sigma_audio_play(int kind,float volume){
    if(kind<0||kind>=5||!(volume>0))return;if(volume>1)volume=1;auto &v=voices[stacking?(next_voice++%4):0];if(!release_voice(v))return;
    unsigned samples;
    if(use_custom&&custom_samples[kind]){
        unsigned channels=custom_channels[kind],rate=custom_rate[kind];
        if(open_voice(v,channels,rate)){
            samples=custom_samples[kind];
            for(unsigned i=0;i<samples;i++){int s=(int)(custom_pcm[kind][i]*volume);if(s>32767)s=32767;if(s<-32768)s=-32768;v.pcm[i]=(short)s;}
        }else{
            unsigned frames=custom_samples[kind]/channels;
            samples=resample_into(custom_pcm[kind],frames,channels,rate,v.pcm,volume);
            if(!samples||!open_voice(v,channels,44100))return;
        }
    }else{
        if(!open_voice(v,1,22050))return;
        decode_adpcm(clips[kind],v.pcm,volume);samples=clips[kind].samples;
    }
    v.header={};v.header.data=(char *)v.pcm;v.header.bytes=samples*2;if(audio_prepare(v.device,&v.header,sizeof v.header))return;v.prepared=true;if(audio_write(v.device,&v.header,sizeof v.header))release_voice(v);
}
extern "C" void sigma_audio_stop(){for(auto &v:voices)if(v.device&&release_voice(v)){audio_close(v.device);v.device=nullptr;}}
