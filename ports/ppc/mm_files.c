#include "endpoint.h"
extern int OSDynLoad_Acquire(const char*,U32*),OSDynLoad_FindExport(U32,int,const char*,void*);
extern int mm_language(void);
extern const char*mm_language_name(int);
extern int mm_stream_override(const char*,char*,int);
extern void Dvar_SetFromStringByName(const char*,const char*);
static U8 client[0x1700] __attribute__((aligned(64))),command[0xa80] __attribute__((aligned(64)));
static U32 core,ready;
static int(*add)(void*,int),(*open)(void*,void*,const char*,const char*,int*,int),(*close)(void*,void*,int,int);
static void(*init)(void*);
static int(*read_header)(void*,void*,void*,U32,U32,int,U32,int);
static U8 header[320] __attribute__((aligned(64)));
static int valid_pack_zone(const char *name,U32 n,int fd){
 if(n>=32)return 0;
 if(!read_header){if(OSDynLoad_FindExport(core,0,"FSReadFile",&read_header)){read_header=0;return 0;}if(!read_header)return 0;}
 if(read_header(client,command,header,1,sizeof(header),fd,0,-1)!=(int)sizeof(header))return 0;
 /* Cafe's authored and unsigned magic variants. The shipped v148 assets use
    the PHEEBs71 header, embedded zone name and first chunk at 0x138. */
 const char *magic="TAff0100",*auth="PHEEBs71";
 for(int i=0;i<8;++i){
  if(header[i]!=(U8)magic[i]&&!(i==4&&header[i]=='u'))return 0;
  if(header[12+i]!=(U8)auth[i])return 0;
 }
 if(header[8]||header[9]||header[10]||header[11]!=148)return 0;
 for(U32 i=0;i<n;++i)if(header[24+i]!=(U8)name[i])return 0;
 return !header[24+n]&&(header[312]||header[313]||header[314]||header[315]);
}
static int zone_available(const char*map,int pack){
 U32 n=0;while(map[n]){char c=map[n];if(n>=63||!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return 0;++n;}if(!n)return 0;
 if(!ready){if(!core&&OSDynLoad_Acquire("coreinit.rpl",&core))return 0;
  if(OSDynLoad_FindExport(core,0,"FSAddClient",&add)||OSDynLoad_FindExport(core,0,"FSInitCmdBlock",&init)||OSDynLoad_FindExport(core,0,"FSOpenFile",&open)||OSDynLoad_FindExport(core,0,"FSCloseFile",&close))return 0;
  init(command);if(add(client,-1))return 0;ready=1;
 }
 char path[160];const char*prefix="/vol/content/";int j=0;while(*prefix)path[j++]=*prefix++;
 const char*language=mm_language_name(mm_language());if(!language||!*language)return 0;
 for(int k=0;language[k];++k){if(k>=24)return 0;char c=language[k];if(c>='A'&&c<='Z')c+=32;if(c<'a'||c>'z')return 0;path[j++]=c;}path[j++]='/';
 for(U32 i=0;i<n;++i)path[j++]=map[i];path[j++]='.';path[j++]='f';path[j++]='f';path[j]=0;
 /* Follow the exact registered stream override used by the zone loader.
  * DLC/AOC maps need not exist in /vol/content; do not invent mount paths. */
 char resolved[640]={0};mm_stream_override(path,resolved,sizeof(resolved));
 if(!resolved[0])return 0;
 resolved[sizeof(resolved)-1]=0;if(!pack)Dvar_SetFromStringByName("ub_mm_map_path",resolved);
 int fd=-1,rc=open(client,command,resolved,"r",&fd,-1);
 if(rc){int k=0;while(path[k]&&path[k]==resolved[k])++k;if(path[k]!=resolved[k]){if(!pack)Dvar_SetFromStringByName("ub_mm_map_path",path);rc=open(client,command,path,"r",&fd,-1);}}

 if(pack){if(rc)return 0;int valid=valid_pack_zone(map,n,fd);close(client,command,fd,-1);return valid;}
 char result[16],digits[12];unsigned v=rc<0?(unsigned)(-(rc+1))+1:(unsigned)rc;int k=0;j=0;if(rc<0)result[j++]='-';do{digits[k++]=(char)('0'+v%10);v/=10;}while(v);while(k)result[j++]=digits[--k];result[j]=0;
 Dvar_SetFromStringByName("ub_mm_map_result",result);
 if(rc)return 0;close(client,command,fd,-1);return 1;
}
int mm_map_available(const char*map){return zone_available(map,0);}
int mm_pack_zone_available(const char*map){return zone_available(map,1);}

