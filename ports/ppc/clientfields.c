#include "host_runtime.h"
#include "schema.h"
extern volatile U32 active,stage,session_modes;
extern U32 clientfield_server_hash;
extern int is_server_running(void);
extern void *OSGetCurrentThread(void);
extern U32 saved_clientfield_crc(const void*,U32),saved_clientfield_hash(void*);
extern void saved_clientfield_compare(U32);
extern const char*SL_ConvertToString(U32);
extern U32 Com_BlockChecksumKey32(const void*,U32,U32);
extern void OSReport(const char*,...);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern void CL_ConsolePrint(int,int,const char*,int,int,int);
static void *hash_thread;
static U32 native_hash,field_count,last_native,last_local,last_server,last_count,valid;
extern void*Dvar_FindVar(const char*);extern const char*Dvar_GetString(const void*);
static int zm_host_registration(void){
 if(active||(session_modes&18)!=18||(session_modes&4))return 0;
 void*d=Dvar_FindVar("ub_unc_host");const char*s=d?Dvar_GetString(d):0;
 return s&&s[0]=='1'&&!s[1];
}
/* Normalize BOTH the hosting server and its local rendering client during
 * registration, before either writes state. Waiting for a remote snapshot
 * would reinterpret already-populated fields and leave loopback mismatched. */
static int direct(void){return (active&&stage==2&&!is_server_running())||host_scope()||zm_host_registration();}
void pc_clientfield_reset(void){if(hash_thread==OSGetCurrentThread())hash_thread=0;}
static U32 word(const void*p,U32 off){return *(const U32*)((const U8*)p+off);}
static U32 le_crc(U32 crc,U32 value){
 U8 b[4];for(int i=0;i<4;++i)b[i]=(U8)(value>>(8*i));
 return Com_BlockChecksumKey32(b,4,crc);
}
U32 pc_clientfield_crc(const void*field,U32 crc){
 if(!direct()||hash_thread!=OSGetCurrentThread())return saved_clientfield_crc(field,crc);
 /* Audited Cafe BG_ClientFieldCRC: name token +0xc, type +0x14,
    float range +0x18/+0x1c, numBits +0x30. Nothing is mutated. */
 const char*name=SL_ConvertToString(*(const unsigned short*)((const U8*)field+0xc));
 U32 size=0;while(name[size])++size;
 U32 bits=word(field,0x30),type=word(field,0x14);
 native_hash=saved_clientfield_crc(field,native_hash);++field_count;
 crc=Com_BlockChecksumKey32(name,size,crc);
 crc=le_crc(crc,bits);crc=le_crc(crc,type);
 if(type==1){crc=le_crc(crc,word(field,0x18));crc=le_crc(crc,word(field,0x1c));}
 return le_crc(crc,type);
}
#include "zm_clientfields_general.inc"
U32 pc_clientfield_hash(void*system){
 if(!direct()||hash_thread)return saved_clientfield_hash(system);
 hash_thread=OSGetCurrentThread();native_hash=field_count=0;
 U32 crc=saved_clientfield_hash(system);
 if(session_modes&16){
  U32 wire=0;int converted=zm_clientfield_layout(system,crc,&wire);
  OSReport("[F34 ZM clientfields] native_pc=%08x wire=%08x remapped=%u reserved=%u schema=%s\n",crc,converted?wire:crc,converted,zm_reserved,zm_layout_detail);
  Dvar_SetFromStringByName("ub_cf_zm_layout",zm_layout_status);
  Dvar_SetFromStringByName("ub_cf_zm_schema",zm_layout_detail);
  zm_publish_diff();                                           /* F111: what zm_force found, for the support log */
  if(converted)crc=wire;
 }
 hash_thread=0;last_native=native_hash;last_local=crc;last_count=field_count;
 OSReport("[PC5 clientfields] %u fields native=%08x PC=%08x\n",last_count,last_native,last_local);
 return crc;
}
static char*append(char*p,const char*s){while(*s)*p++=*s++;*p=0;return p;}
static char*hex(char*p,U32 n){const char*t="0123456789abcdef";for(int i=7;i>=0;--i)*p++=t[(n>>(4*i))&15];*p=0;return p;}
void pc_clientfield_status(void){
 if(!valid)return;
 char b[160],*p=append(b,"[PC5] Clientfields: local=");p=hex(p,last_local);
 p=append(p," server=");p=hex(p,last_server);p=append(p," native=");p=hex(p,last_native);
 p=append(p,last_local==last_server?" MATCH\n":" MISMATCH (definitions differ or hash decode differs)\n");
 (void)p;CL_ConsolePrint(0,0,b,0,0,0);
}
void pc_clientfield_compare(U32 crc){
 if(direct()){
  last_local=crc;last_server=clientfield_server_hash;valid=1;
  char b[9];hex(b,crc);Dvar_SetFromStringByName("ub_cf_local",b);
  hex(b,last_server);Dvar_SetFromStringByName("ub_cf_server",b);
  hex(b,last_native);Dvar_SetFromStringByName("ub_cf_native",b);
  Dvar_SetFromStringByName("ub_cf_match",crc==last_server?"1":"0");
  OSReport("[PC5 clientfields] compare local=%08x server=%08x native=%08x fields=%u\n",crc,last_server,last_native,last_count);
  pc_clientfield_status();
 }
 /* Keep the original demo/active-client checks and real mismatch rejection. */
 saved_clientfield_compare(crc);
}

extern void*OSGetThreadSpecific(int);extern unsigned short native_bgs_slot;
extern U32 saved_host_clientfield_get(void);
U32 host_clientfield_get(void){
 if(!host_scope())return saved_host_clientfield_get();
 U8*t=OSGetThreadSpecific(0);U8*bgs=t?*(U8**)(t+native_bgs_slot):0;
 void*system=bgs?*(void**)(bgs+4):0;
 return system?pc_clientfield_hash(system):saved_host_clientfield_get();
}
