#include "endpoint.h"
extern volatile U8 client_ui[];
extern volatile U32 active,stage;
extern int join_local;
extern U8*pc_client_connections,*pc_client_actives;
extern float DB_GetLoadedFraction(void);
extern U32 Sys_Milliseconds(void);
extern void pc_log_write(void),Dvar_SetFromStringByName(const char*,const char*);
/* CL_SetCGameTime holds a primed client until the fastfiles finish and a new
   snapshot arrives; CL_FirstSnapshot then waits for one the host marks active.
   Record each gate once a second so a stuck join shows which one held it. */
static void gate(const char*key,U32 n){char t[12],b[12];int i=0,j=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName(key,b);}
void join_gates_frame(void){
 U32 now=Sys_Milliseconds();
 static U32 entered,last,reports;
 U32 state=active&&stage==2&&(U32)join_local<4?*(volatile U32*)(client_ui+(U32)join_local*0x464+8):0;
 if(state<8||state>9){entered=0;return;}
 if(!entered){entered=now;last=now-1000;reports=0;}
 if(now-last<1000||!pc_client_connections||!pc_client_actives)return;
 last=now;
 const U8*c=pc_client_connections+(U32)join_local*0x358a8,*a=pc_client_actives+(U32)join_local*0x8c840;
 gate("ub_join_gate_seconds",(now-entered)/1000);gate("ub_join_gate_state",state);
 gate("ub_join_gate_db",(U32)(int)(DB_GetLoadedFraction()*1000.0f));gate("ub_join_gate_textures",c[0x2434d]);
 gate("ub_join_gate_valid",*(const U32*)(a+0x50));gate("ub_join_gate_flags",*(const U32*)(a+0x54));
 gate("ub_join_gate_new",*(const U32*)(a+0x2ab8));
 /* Save the evidence at 30 s, 60 s and 120 s, not on every second of a normal load. */
 U32 mark=reports==0?30000:reports==1?60000:reports==2?120000:0xffffffffu;
 if(now-entered>=mark){++reports;pc_log_write();}
}
