
#include <windows.h>
#include "unc_voice_codec.h"
namespace {
HMODULE library;
typedef void* (__cdecl *CreateFn)(int);
typedef void (__cdecl *DestroyFn)(void*);
typedef int (__cdecl *EncodeFn)(void*,short*,char*);
typedef int (__cdecl *DecodeFn)(void*,char*,int,short*);
CreateFn create; DestroyFn destroy; EncodeFn encode; DecodeFn decode;
bool load() {
 if(library)return true;
 wchar_t path[MAX_PATH]; DWORD n=GetModuleFileNameW(NULL,path,MAX_PATH);
 if(!n||n>=MAX_PATH)return false;
 wchar_t *slash=wcsrchr(path,L'\\'); if(!slash)return false;
 if((slash-path)+21>=MAX_PATH)return false;
 wcscpy_s(slash+1,MAX_PATH-(slash-path)-1,L"unc_voice_codec.dll");
 HMODULE candidate=LoadLibraryExW(path,NULL,LOAD_WITH_ALTERED_SEARCH_PATH);
 if(!candidate)return false;
 create=(CreateFn)GetProcAddress(candidate,"UNCCodec_Create");
 destroy=(DestroyFn)GetProcAddress(candidate,"UNCCodec_Destroy");
 encode=(EncodeFn)GetProcAddress(candidate,"UNCCodec_Encode");
 decode=(DecodeFn)GetProcAddress(candidate,"UNCCodec_Decode");
 if(!create||!destroy||!encode||!decode){FreeLibrary(candidate);return false;}
 library=candidate;return true;
}
}
void *UNCVoiceCodec_Create(int encoding){return load()?create(encoding):NULL;}
void UNCVoiceCodec_Destroy(void*p){if(p&&destroy)destroy(p);}
int UNCVoiceCodec_Encode(void*p,short*pcm,char*wire){return encode?encode(p,pcm,wire):-1;}
int UNCVoiceCodec_Decode(void*p,char*wire,int n,short*pcm){return decode?decode(p,wire,n,pcm):-1;}

static SRWLOCK voiceLock = SRWLOCK_INIT;
void UNCVoiceCodec_Lock(){ AcquireSRWLockExclusive(&voiceLock); }
void UNCVoiceCodec_Unlock(){ ReleaseSRWLockExclusive(&voiceLock); }
