#include "schema.h"
typedef struct {U8 bytes[64];} Msg;
extern volatile U32 active,stage;
extern const U32*gametype_settings_ddl;
extern void *OSGetCurrentThread(void);
extern int saved_settings_read(Msg*),saved_settings_decompress(const U8*,int,U8*,int);
extern void OSReport(const char*,...),Dvar_SetFromStringByName(const char*,const char*);
extern void CL_ConsolePrint(int,int,const char*,int,int,int);
extern void pc_log_write(void);
extern U8 native_gametype_buffer[3072];
static U8 prior_settings[3072];
int pc_settings_in_progress(void);
const U8*pc_settings_prior(void){return prior_settings;}
static void*settings_thread;
static U32 valid,last_length,last_inflated,last_wire_version,last_local_version,last_code,last_result,decompressed;
/* A PC host's game settings arrive in two places, both through Com_GametypeSettings_Read: the gamestate
   when a match loads (stage 2) and every party state in its lobby (stage 3). That function decompresses
   straight into the live buffer and keeps the bytes when the DDL load fails, so an unconverted PC v30 copy
   was read at Wii U v27 offsets in the lobby: Create a Class showed a budget of 0. Convert both. */
static int pc_session(void){return active&&(stage==2||stage==3);}
static U32 word(const Msg*m,int off){return *(const U32*)(m->bytes+off);}
static U32 be32(const U8*p){return ((U32)p[0]<<24)|((U32)p[1]<<16)|((U32)p[2]<<8)|p[3];}
static int peek(const Msg*m,U32 at,U8*out){
 U32 n=word(m,0x14),split=word(m,0x18);
 if(n>0x100000||split>0x100000||at>=n+split)return 0;
 const U8*p=*(const U8*const*)(m->bytes+(at<n?8:12));
 if(!p)return 0;*out=p[at<n?at:at-n];return 1;
}
static char*append(char*p,const char*s){while(*s)*p++=*s++;*p=0;return p;}
static char*decimal(char*p,U32 n){char t[12];int i=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)*p++=t[--i];*p=0;return p;}
static void number(const char*name,U32 n){char b[16];decimal(b,n);Dvar_SetFromStringByName(name,b);}
void pc_settings_status(void){
 if(!valid)return;
 char b[200],*p=append(b,"[PC10] Settings: compressed=");p=decimal(p,last_length);
 p=append(p," inflated=");p=decimal(p,last_inflated);p=append(p," DDL=");p=decimal(p,last_wire_version);
 p=append(p," local=");p=decimal(p,last_local_version);p=append(p," code=");p=decimal(p,last_code);
 p=append(p,last_result?" OK\n":" FAILED\n");(void)p;CL_ConsolePrint(0,0,b,0,0,0);
}
int pc_settings_decompress(const U8*src,int n,U8*dst,int cap){
 int result=saved_settings_decompress(src,n,dst,cap);
 if(settings_thread==OSGetCurrentThread()&&pc_session()){
  decompressed=1;last_inflated=result>0?(U32)result:0;
  if(result>=48&&cap>=48){char header[33];const char*digits="0123456789abcdef";for(int i=0;i<16;++i){header[i*2]=digits[dst[i]>>4];header[i*2+1]=digits[dst[i]&15];}header[32]=0;Dvar_SetFromStringByName("ub_gts_header",header);last_wire_version=be32(dst+4);last_code=((U32)dst[10]<<8)|dst[11];}
  number("ub_gts_inflated",last_inflated);number("ub_gts_wire_ddl",last_wire_version);number("ub_gts_code",last_code);
  Dvar_SetFromStringByName("ub_gts_status",result>0?"inflated_awaiting_ddl":"decompression_failed");pc_log_write();
  /* F110: written when it differs from the last one written. A PC lobby sends its settings about twice a second. */
  {static U32 shown_line[6];U32 this_line[6]={(U32)n,n>0?src[0]:0u,n>1?src[1]:0u,(U32)result,last_wire_version,last_code};int same=1;
   for(int i=0;i<6;++i){if(shown_line[i]!=this_line[i])same=0;shown_line[i]=this_line[i];}
   if(!same)OSReport("[PC10 settings] compressed=%d zlib=%02x%02x inflated=%d DDL=%u code=%u\n",n,n>0?src[0]:0,n>1?src[1]:0,result,last_wire_version,last_code);}
 }
 return result;
}
int pc_settings_body(Msg*m){
 if(!pc_session()||settings_thread)return saved_settings_read(m);
 settings_thread=OSGetCurrentThread();valid=1;decompressed=0;
 for(int i=0;i<3072;++i)prior_settings[i]=native_gametype_buffer[i];
 Dvar_SetFromStringByName("ub_gts_convert_status","not_attempted");Dvar_SetFromStringByName("ub_gts_convert_field","");number("ub_gts_convert_mapped",0);number("ub_gts_convert_source_only",0);number("ub_gts_convert_native_only",0);number("ub_gts_converted_ddl",0);
 last_length=last_inflated=last_wire_version=last_code=last_result=0;
 Dvar_SetFromStringByName("ub_gts_header","");
 last_local_version=gametype_settings_ddl?gametype_settings_ddl[0]:0;
 U32 at=word(m,0x1c);U8 lo,hi;
 if(peek(m,at,&lo)&&peek(m,at+1,&hi))last_length=(U32)lo|((U32)hi<<8);
 number("ub_gts_read_start",at);number("ub_gts_read_end",at);number("ub_gts_overflow",word(m,0));number("ub_gts_length",last_length);number("ub_gts_local_ddl",last_local_version);
 number("ub_gts_inflated",0);number("ub_gts_wire_ddl",0);number("ub_gts_code",0);number("ub_gts_result",0);
 Dvar_SetFromStringByName("ub_gts_status","reading");pc_log_write();
 int result=saved_settings_read(m);settings_thread=0;last_result=!!result;
 /* The native read decompresses into the live buffer before it validates, and keeps the bytes when it
    fails: put the last good settings back. */
 if(!result)for(int i=0;i<3072;++i)native_gametype_buffer[i]=prior_settings[i];
 number("ub_gts_read_end",word(m,0x1c));number("ub_gts_overflow",word(m,0));
 number("ub_gts_code",last_code);number("ub_gts_result",last_result);
 number("ub_gts_length",last_length);number("ub_gts_inflated",last_inflated);
 number("ub_gts_wire_ddl",last_wire_version);number("ub_gts_local_ddl",last_local_version);
 const char*status=result?"ok":!decompressed?"length_or_stream":!last_inflated?"decompression_failed":"ddl_or_settings_validation";
 Dvar_SetFromStringByName("ub_gts_status",status);
 {static int shown_result=-99;static const char*shown_status;static U32 shown_local;       /* F110: on a change only, as above */
  if(result!=shown_result||status!=shown_status||last_local_version!=shown_local){
   shown_result=result;shown_status=status;shown_local=last_local_version;
   OSReport("[PC10 settings] result=%d status=%s local DDL=%u\n",result,status,last_local_version);pc_settings_status();}}
 pc_log_write();return result;
}
void pc_settings_reset(void){if(settings_thread==OSGetCurrentThread())settings_thread=0;}

int pc_settings_in_progress(void){return pc_session()&&settings_thread==OSGetCurrentThread();}
