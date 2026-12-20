#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "snapshots.c"
volatile U32 active=1,stage=2;int join_local;
static int scoped=1,success=1,fragment,logs,out_number=10,out_time=100;
static U8 globals[64];static char status[96];
static U32 now,writes;
U32 Sys_Milliseconds(void){return now;}
int pc_codec_active(void){return scoped;}
void Dvar_SetFromStringByName(const char*k,const char*v){++writes;if(!strcmp(k,"ub_snap_status"))strcpy(status,v);}
void pc_log_write(void){++logs;}
U8*snapshot_globals(int local){assert(local==0);return globals;}
void saved_snapshot_number(int local,int*n,int*t){(void)local;*n=out_number;*t=out_time;}
int saved_netchan(void*c,void*m){
 if(!success)return 0;
 U8*p=*(U8**)((U8*)m+8);U32 seq=((U32)p[0]|((U32)p[1]<<8)|((U32)p[2]<<16)|((U32)p[3]<<24))&0x1fffffffu;
 *(U32*)((U8*)c+12)=seq;
 if(fragment){p[0]=(U8)(seq>>24);p[1]=(U8)(seq>>16);p[2]=(U8)(seq>>8);p[3]=(U8)seq;}
 return 1;
}
int main(void){
 union {void*align;U8 b[64];} m={0},c={0};U8 data[16];*(U8**)(m.b+8)=data;*(U32*)(m.b+0x14)=16;
 /* Includes sign transition 127->128 and byte carry 255->256. */
 for(fragment=0;fragment<2;++fragment)for(U32 seq=1;seq<1025;++seq){
  U32 raw=seq|(fragment?0x80000000u:0);memset(data,0xa5,sizeof(data));
  for(int i=0;i<4;++i)data[i]=(U8)(raw>>(i*8));
  assert(pc_netchan(c.b,m.b)==1);
  U32 native=((U32)data[0]<<24)|((U32)data[1]<<16)|((U32)data[2]<<8)|data[3];assert(native==seq);
  for(int i=4;i<16;++i)assert(data[i]==0xa5);
 }
 assert(accepted==2048&&fragmented==1024&&normalized==1024);
 success=0;memset(data,0x33,16);assert(!pc_netchan(c.b,m.b));assert(data[0]==0x33&&accepted==2048);
 scoped=0;success=1;fragment=0;memset(data,0,16);data[0]=1;pc_netchan(c.b,m.b);assert(data[0]==1&&data[3]==0&&accepted==2048);
 active=0;scoped=1;data[0]=0x34;data[1]=0x12;data[2]=data[3]=0;
 pc_netchan(c.b,m.b);assert(data[0]==0x34&&data[1]==0x12&&data[2]==0&&data[3]==0&&accepted==2048);active=1;
 int n,t;pc_snapshot_number(0,&n,&t);assert(logs==1&&!strcmp(status,"tracking"));
 *(U32*)(globals+0x1c)=11;pc_snapshot_number(0,&n,&t);assert(logs==2&&regressions==1&&strstr(status,"regressed"));assert(n==10&&*(U32*)(globals+0x1c)==11);
 active=0;pc_snapshot_number(0,&n,&t);assert(logs==2);
 pc_snapshot_reset();active=1;*(U32*)(globals+0x1c)=0;writes=0;
 pc_snapshot_number(0,&n,&t);assert(writes==12&&logs==3);
 for(int i=0;i<20;++i){now+=49;++out_number;pc_snapshot_number(0,&n,&t);}
 assert(writes==12&&last_number==out_number);now=1000;++out_number;pc_snapshot_number(0,&n,&t);assert(writes==24);
 *(U32*)(globals+0x1c)=out_number+1;pc_snapshot_number(0,&n,&t);assert(writes==36&&logs==4);
 pc_snapshot_number(0,&n,&t);assert(writes==36&&logs==4);
 *(U32*)(globals+0x1c)=0;pc_snapshot_number(0,&n,&t);assert(writes==48&&!strcmp(status,"tracking"));
 puts("PASS: 2048 fragmented/plain sequence headers; rejected/native paths unchanged; pre-error logging retains native failure");
}
