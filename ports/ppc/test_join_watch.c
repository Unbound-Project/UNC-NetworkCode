#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "join_watch.c"
volatile U8 client_ui[4*0x464+16];
volatile U32 active,stage;int join_local;static U8 connections[0x358a8],actives[0x8c840];U8*pc_client_connections,*pc_client_actives;
static float loaded=1.0f;static int log_writes;static U32 ms;
float DB_GetLoadedFraction(void){return loaded;}void pc_log_write(void){++log_writes;}U32 Sys_Milliseconds(void){return ms;}
static char gate_state[16],gate_db[16],gate_textures[16],gate_valid[16],gate_flags[16],gate_new[16],gate_seconds[16];
void Dvar_SetFromStringByName(const char*k,const char*v){
 if(!strcmp(k,"ub_join_gate_state"))strcpy(gate_state,v);else if(!strcmp(k,"ub_join_gate_db"))strcpy(gate_db,v);
 else if(!strcmp(k,"ub_join_gate_textures"))strcpy(gate_textures,v);else if(!strcmp(k,"ub_join_gate_valid"))strcpy(gate_valid,v);
 else if(!strcmp(k,"ub_join_gate_flags"))strcpy(gate_flags,v);else if(!strcmp(k,"ub_join_gate_new"))strcpy(gate_new,v);
 else{assert(!strcmp(k,"ub_join_gate_seconds"));strcpy(gate_seconds,v);}
}
static void set_connected(U32 state){*(volatile U32*)(client_ui+8)=state;}
static void frame(void){join_gates_frame();}
int main(void){
 /* Silent unless a UNC join is loading or primed, then once a second, with saved evidence at 30, 60 and 120 s. */
 pc_client_connections=connections;pc_client_actives=actives;set_connected(9);ms=100000;frame();assert(!gate_state[0]&&!log_writes);
 active=1;stage=2;join_local=0;set_connected(9);frame();assert(gate_state[0]=='9'&&!strcmp(gate_seconds,"0"));
 loaded=0.5f;connections[0x2434d]=1;*(U32*)(actives+0x50)=1;*(U32*)(actives+0x54)=2;*(U32*)(actives+0x2ab8)=1;
 ms+=999;frame();assert(strcmp(gate_db,"500"));ms+=1;frame();
 assert(!strcmp(gate_db,"500")&&!strcmp(gate_textures,"1")&&!strcmp(gate_valid,"1")&&!strcmp(gate_flags,"2")&&!strcmp(gate_new,"1")&&!strcmp(gate_seconds,"1"));
 ms+=28000;frame();assert(!log_writes);ms+=1000;frame();assert(log_writes==1);ms+=1000;frame();assert(log_writes==1);
 ms+=30000;frame();assert(log_writes==2);ms+=60000;frame();assert(log_writes==3);ms+=500000;frame();assert(log_writes==3);
 set_connected(10);frame();set_connected(9);ms+=5000;frame();assert(!strcmp(gate_seconds,"0")&&log_writes==3);
 puts("PASS: join gates silent outside a UNC load, once a second inside one, saved at 30, 60 and 120 s, reset on reaching the match");
}
