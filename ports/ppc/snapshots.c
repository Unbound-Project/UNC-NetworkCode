#include "endpoint.h"
extern volatile U32 active,stage;
extern int join_local,pc_codec_active(void);
extern int saved_netchan(void*,void*);
extern void saved_snapshot_number(int,int*,int*);
extern U8 *snapshot_globals(int);
extern void Dvar_SetFromStringByName(const char*,const char*),pc_log_write(void);
extern U32 Sys_Milliseconds(void);
static U32 accepted,normalized,fragmented,last_wire,last_native,regressions;
static int last_number,last_time,seen,last_error;
static U32 report_time;
void pc_snapshot_reset(void){
 if(!seen&&!accepted)return;
 seen=last_number=last_time=last_error=0;
 accepted=normalized=fragmented=last_wire=last_native=regressions=report_time=0;
}
static void value(const char*k,U32 v){char b[12],t[12];int n=0,j=0;do{t[n++]=(char)('0'+v%10);v/=10;}while(v);while(n)b[j++]=t[--n];b[j]=0;Dvar_SetFromStringByName(k,b);}
/* The native CL_PacketEvent raw-loads this header AFTER Netchan_Process.
   Unfragmented PC input still has LE bytes; reassembled input already has
   a native header. Use the decoder's accepted sequence for both paths. */
int pc_netchan(void*channel,void*msg){
 int scoped=active&&stage==2&&pc_codec_active();
 U8 *m=msg;U8 *p=*(U8**)(m+8);U32 wire=0;
 if(scoped&&*(U32*)(m+0x14)>=4)wire=(U32)p[0]|((U32)p[1]<<8)|((U32)p[2]<<16)|((U32)p[3]<<24);
 int result=saved_netchan(channel,msg);
 if(scoped&&result){
  p=*(U8**)(m+8);U32 seq=*(U32*)((U8*)channel+12);
  last_wire=wire;last_native=seq;++accepted;if(wire&0x80000000u)++fragmented;
  U8 header[4]={(U8)(seq>>24),(U8)(seq>>16),(U8)(seq>>8),(U8)seq};
  int changed=0;for(int i=0;i<4;++i){changed|=p[i]!=header[i];p[i]=header[i];}if(changed)++normalized;
 }
 return result;
}
void pc_snapshot_number(int local,int*n,int*time){
 saved_snapshot_number(local,n,time);
 if(!active||stage!=2){seen=0;return;}
 if(local!=join_local)return;
 U8 *cg=snapshot_globals(local);U32 latest=*(U32*)(cg+0x1c);
 int regression=*n<(int)latest;
 if(seen&&*n==last_number&&regression==last_error)return;
 U32 now=Sys_Milliseconds();
 if(regression)++regressions;
 if(!seen||regression!=last_error||now-report_time>=1000){
  value("ub_snap_previous",(U32)last_number);value("ub_snap_number",(U32)*n);
  value("ub_snap_latest",latest);value("ub_snap_time",(U32)*time);value("ub_snap_previous_time",(U32)last_time);
  value("ub_snap_wire",last_wire);value("ub_snap_decoded",last_native);
  value("ub_snap_accepted",accepted);value("ub_snap_normalized",normalized);value("ub_snap_fragmented",fragmented);
  value("ub_snap_regressions",regressions);
  Dvar_SetFromStringByName("ub_snap_status",regression?"number_regressed_before_CG_ProcessSnapshots":"tracking");
  /* Preserve the native error. Flush evidence before it unwinds the frame. */
  if(regression||!seen)pc_log_write();
  report_time=now;
 }
 last_number=*n;last_time=*time;last_error=regression;seen=1;
}
