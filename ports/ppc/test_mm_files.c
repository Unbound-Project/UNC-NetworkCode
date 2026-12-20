#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mm_files.c"
static int opened,closed,dlc,missing;static char last[640],result[30];
int OSDynLoad_Acquire(const char*s,U32*p){return -1;}
int OSDynLoad_FindExport(U32 a,int b,const char*c,void*d){return -1;}
int mm_language(void){return 0;}const char*mm_language_name(int l){return "English";}
void Dvar_SetFromStringByName(const char*k,const char*v){if(!strcmp(k,"ub_mm_map_path"))strcpy(last,v);if(!strcmp(k,"ub_mm_map_result"))strcpy(result,v);}
int mm_stream_override(const char*in,char*out,int cap){assert(cap==640);if(dlc){assert(!strcmp(in,"/vol/content/english/mp_downhill.ff"));snprintf(out,cap,"/vol/aoc/test/0010/english/mp_downhill.ff");return 3;}snprintf(out,cap,"%s",in);return 0;}
static int fopen_test(void*c,void*b,const char*path,const char*mode,int*fd,int mask){assert(!strcmp(mode,"r")&&mask==-1);++opened;if(missing)return -6;*fd=33;return 0;}
static int fclose_test(void*c,void*b,int fd,int mask){assert(fd==33);++closed;return 0;}
static unsigned char test_header[320];static int header_bytes=320;
static int read_probe(void*c,void*b,void*out,U32 size,U32 n,int fd,U32 flags,int mask){
 assert(fd==33&&mask==-1&&!flags&&out==header&&!( (__UINTPTR_TYPE__)out & 63)&&size==1&&n==320);
 memcpy(out,test_header,n);return header_bytes;
}
int main(void){ready=1;open=fopen_test;close=fclose_test;
 assert(mm_map_available("mp_raid")&&opened==1&&closed==1&&!strcmp(last,"/vol/content/english/mp_raid.ff"));
 dlc=1;assert(mm_map_available("mp_downhill")&&closed==2&&!strcmp(last,"/vol/aoc/test/0010/english/mp_downhill.ff"));
 missing=1;assert(!mm_map_available("mp_downhill")&&closed==2&&!strcmp(result,"-6"));
 assert(!mm_map_available("../mp_downhill")&&!mm_map_available("")&&opened==4);
 missing=0;read_header=read_probe;strcpy(last,"preserve UI diagnostic");
 memcpy(test_header,"TAff0100\0\0\0\x94PHEEBs71",20);strcpy((char*)test_header+24,"mp_downhill");test_header[315]=17;
 assert(mm_pack_zone_available("mp_downhill")&&!strcmp(last,"preserve UI diagnostic"));
 test_header[4]='u';assert(mm_pack_zone_available("mp_downhill"));
 test_header[4]='?';assert(!mm_pack_zone_available("mp_downhill"));test_header[4]='0';
 test_header[11]=147;assert(!mm_pack_zone_available("mp_downhill"));test_header[11]=148;
 test_header[12]='X';assert(!mm_pack_zone_available("mp_downhill"));test_header[12]='P';
 test_header[24]='x';assert(!mm_pack_zone_available("mp_downhill"));test_header[24]='m';
 test_header[315]=0;assert(!mm_pack_zone_available("mp_downhill"));test_header[315]=17;
 int closed_before=closed;header_bytes=56;assert(!mm_pack_zone_available("mp_downhill")&&closed==closed_before+1);
 assert(mm_map_available("mp_downhill")); /* ordinary selector is unchanged */
 puts("PASS: named AOC/base FF header proof; signed/unsigned v148, wrong title/platform/content and short files rejected; handles closed");
 puts("PASS: native stream override recognizes AOC maps, base maps remain valid, missing files fail closed and handles close");return 0;}
