#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "settings.c"
void pc_log_write(void){}
U8 native_gametype_buffer[3072];
volatile U32 active,stage;static U32 ddl[]={30,20393};const U32*gametype_settings_ddl=ddl;
static int fail_inflate,fail_ddl,native_calls,converting=-1;static U8 header[48],input[8]={0x78,0x9c};static char status_value[64];
void*OSGetCurrentThread(void){return (void*)1;}
void OSReport(const char*f,...){(void)f;}
void CL_ConsolePrint(int a,int b,const char*s,int d,int e,int f){(void)a;(void)b;(void)d;(void)e;(void)f;assert(strstr(s,"Settings:"));}
void Dvar_SetFromStringByName(const char*k,const char*v){if(!strcmp(k,"ub_gts_status"))snprintf(status_value,sizeof(status_value),"%s",v);}
int saved_settings_decompress(const U8*s,int n,U8*d,int cap){assert(s==input&&n==8&&cap==48);if(fail_inflate)return -1;memcpy(d,header,48);return 48;}
/* The DDL bridge converts PC v30 settings only while this reports a read in progress. */
int saved_settings_read(Msg*m){(void)m;++native_calls;converting=pc_settings_in_progress();U8 out[48];int n=pc_settings_decompress(input,8,out,48);
 /* Like Com_GametypeSettings_Read: the buffer is overwritten whether or not the read then passes. */
 memset(native_gametype_buffer,n>0&&!fail_ddl?0x27:0x30,sizeof(native_gametype_buffer));return n>0&&!fail_ddl;}
static void set(Msg*m,int off,U32 n){memcpy(m->bytes+off,&n,4);}
int main(void){
 Msg m={{0}};U8 wire[]={8,0};const U8*ptr=wire;memcpy(m.bytes+8,&ptr,sizeof(ptr));set(&m,0x14,2);
 header[7]=30;header[11]=2;header[12]=0xbe;header[13]=0xef;
 assert(pc_settings_body(&m)&&!valid&&native_calls==1&&!converting);
 active=1;stage=2;assert(pc_settings_body(&m)&&last_length==8&&last_inflated==48&&last_wire_version==30&&last_local_version==30&&last_code==2&&!settings_thread&&converting==1);
 /* A PC host's lobby (stage 3) sends its settings in every party state: converted too, with diagnostics.
    Any other stage reads them natively, untouched. */
 stage=3;last_length=last_wire_version=0;converting=-1;assert(pc_settings_body(&m)&&last_length==8&&last_wire_version==30&&converting==1&&!settings_thread&&!strcmp(status_value,"ok"));
 stage=1;last_length=77;converting=-1;int before=native_calls;assert(pc_settings_body(&m)&&native_calls==before+1&&last_length==77&&!converting);
 stage=3;active=0;converting=-1;assert(pc_settings_body(&m)&&last_length==77&&!converting);active=1;stage=2;
 assert(native_gametype_buffer[100]==0x27);
 fail_ddl=1;header[7]=31;assert(!pc_settings_body(&m)&&last_wire_version==31&&!strcmp(status_value,"ddl_or_settings_validation"));
 /* A rejected read leaves the last good settings, not the raw bytes. */
 assert(native_gametype_buffer[0]==0x27&&native_gametype_buffer[3071]==0x27);
 fail_inflate=1;assert(!pc_settings_body(&m)&&!last_inflated&&!strcmp(status_value,"decompression_failed"));
 set(&m,0x1c,2);assert(!pc_settings_body(&m)&&!last_length);
 settings_thread=(void*)1;pc_settings_reset();assert(!settings_thread);
 puts("PASS: settings diagnostics, bounded length peek, header decode, original DDL rejection/decompression failure, inactive fallback, last good settings kept on a rejected read, and conversion in a PC host's match and lobby only");return 0;
}
