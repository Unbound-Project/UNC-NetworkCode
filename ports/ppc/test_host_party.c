#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "host_party.c"
volatile U32 active,session_modes=2;U8 native_lobby[0xb300];
static int enabled=1,inparty=1,hosting=1,codec,dispatches,tokenized;static U32 now;static U8 output[128];static int output_n;
int native_party_in(void*p){assert(p==native_lobby);return inparty;}int native_party_host(void*p){assert(p==native_lobby);return hosting;}
static int no_controller;int client_controller(int c){return no_controller?-1:c;}void*Dvar_FindVar(const char*n){(void)n;return (void*)1;}const char*Dvar_GetString(const void*p){(void)p;return enabled?"1":"0";}
static char rej_text[256];static int packet_detail;
void Dvar_SetFromStringByName(const char*k,const char*v){
 if(!strcmp(k,"ub_lobby_rej"))strcpy(rej_text,v);else if(!strncmp(k,"ub_lobby_rej",12)||!strcmp(k,"ub_lobby_verbs"))packet_detail=1;
}void pc_log_write(void){}
U32 Sys_Milliseconds(void){return now;}void*OSGetCurrentThread(void){return (void*)1;}
int pc_scope_enter(void){++codec;return 1;}void pc_scope_leave(int e){if(e)--codec;}
void MSG_Init(HostMsg*m,void*b,int n){memset(m,0,sizeof(*m));memcpy(m->bytes+8,&b,sizeof(b));*(U32*)(m->bytes+0x10)=n;}
static char token_text[128];static int texts;
void host_party_tokenize(const char*c){assert(c[0]=='2'||c[0]=='0');snprintf(token_text,sizeof(token_text),"%s",c);++tokenized;}void host_party_end_tokens(void){--tokenized;}
int host_party_dispatch(void*p,const char*v,int c,const HostAdr*a,HostMsg*m){assert(p==native_lobby&&c==0&&host_party_scope()&&codec&&tokenized&&a->port==4980);
 if(!strcmp(v,"0psack")||!strcmp(v,"0dis")){U8*b=*(U8**)(m->bytes+8);U32 size=*(U32*)(m->bytes+0x14);assert(size==*(U32*)(m->bytes+0x1c)&&!b[size-1]);++texts;++dispatches;return 1;}
 if(!strcmp(v,"0memberJoin")){assert(*(U32*)(m->bytes+0x14)==152);++dispatches;return 1;}assert(!strcmp(v,"2joinParty")||!strcmp(v,"0joinParty"));U8*b=*(U8**)(m->bytes+8);U32 at=*(U32*)(m->bytes+0x1c);assert(le(b+at)==2079&&le(b+at+4)==pc_schema_cold_crc);assert(!*(U32*)(m->bytes+0x18));++dispatches;return 1;}
void native_data(HostMsg*m,const void*b,int n){(void)m;assert(n<=128);memcpy(output,b,n);output_n=n;}
U32 host_lan_ip(void){return 0x0a0000a9;}
int host_remote(const HostAdr*a){return a&&a->type==3&&a->tag==0x5548&&a->tag2==0x4f53;}
int saved_host_party_platform(const HostAdr*a,U8*b){(void)a;(void)b;return 7;}
static void put(U8*b,U32 n){for(int j=0;j<4;++j)b[j]=(U8)(n>>(j*8));}
static int host_party_validate(U8*b,U32 n){PartyHeader header;return parse_party_packet(b,n,&header);}
int main(){
 U8 packet[128]={255,255,255,255};memcpy(packet+4,"2joinParty",11);U32 at=15,n=61;
 put(packet+at,2091);put(packet+at+4,pc_schema_cold_crc);packet[at+27]=1;packet[at+28]=1;packet[at+37]=1;packet[at+38]=42;
 HostAdr a={0x0a0000a1,4980,0x5548,3,0,0x457,0x4f53};
 assert(!host_party_frame_enter());
 U8*member0=native_lobby+0x208;*(U32*)member0=3;*(HostAdr*)(member0+0x94)=(HostAdr){0,0,0,2,0,0,0};assert(!host_party_frame_enter());
 U8*member1=member0+320;*(U32*)member1=3;*(HostAdr*)(member1+0x94)=a;
 int frame_scope=host_party_frame_enter();assert(frame_scope&&host_party_scope());host_party_leave(frame_scope);
 *(U32*)member1=0;assert(!host_party_frame_enter());
 assert(host_party_enabled());assert(host_party_queue(&a,packet,n));assert(accepted==1&&dispatches==0);host_party_frame();assert(dispatches==1&&!codec&&!tokenized&&!host_party_scope());
 /* A cut-off join is never a join. Up to the verb it is plain text, which is allowed through as such. */
 U8 bad[128];for(U32 k=0;k<61;++k){memcpy(bad,packet,sizeof(bad));U32 valid=join_valid;int ok=host_party_validate(bad,k);assert(join_valid==valid&&(k<14||!ok));}
 memcpy(bad,packet,sizeof(bad));bad[at+27]=19;assert(!host_party_validate(bad,n));
 memcpy(bad,packet,sizeof(bad));bad[at+28]=5;assert(!host_party_validate(bad,n));
 memcpy(bad,packet,sizeof(bad));bad[at+4]^=1;assert(!host_party_validate(bad,n));
 for(unsigned i=0;i<4;++i){
  const char *header=i==0?"2joinParty\n":i==1?"0joinParty args":i==2?"2JoinParty":"2joinParty\t";
  U8 alias[128]={255,255,255,255};unsigned length=(unsigned)strlen(header);
  memcpy(alias+4,header,length);unsigned body=4+length+(i!=0);memcpy(alias+body,packet+at,n-at);
  assert(!host_party_validate(alias,body));assert(!host_party_validate(alias,body+n-at));
  assert(host_party_queue(&a,alias,body+n-at));host_party_frame();assert(dispatches==1);
 }
 dropped=0;
 active=1;assert(!host_party_enabled());host_party_queue(&a,packet,n);host_party_frame();assert(dispatches==1);active=0;
 for(int i=0;i<17;++i)host_party_queue(&a,packet,n);assert(head-tail==16&&dropped==1);
 enabled=0;host_party_frame();assert(head==tail&&dispatches==1);enabled=1;
 U8 platform[57],blob[37];assert(host_party_platform(&a,platform)==7);int h=host_party_enter();assert(h);assert(host_party_platform(&a,platform)==1);
 assert(!memcmp(platform,&a,20));host_party_ndir(blob,&a);HostAdr decoded;assert(host_party_decode(&decoded,blob)&&decoded.ip==a.ip&&decoded.port==4980);
 HostMsg m;U8 original[61];memset(original,0x55,61);host_party_write_session(&m,original,61);assert(output_n==61&&!memcmp(output,original,8)&&!memcmp(output+45,original+45,16)&&!memcmp(output+8,"NDIR",4));assert(output[13]==10&&output[16]==169&&output[17]==0x70&&output[18]==0x13);
 host_party_leave(h);assert(!host_party_decode(&decoded,blob));host_party_write_session(&m,original,61);assert(!memcmp(output,original,61));
 U8 member[152]={255,255,255,255};memcpy(member+4,"0memberJoin 1df9e72e",20);
 int before=dispatches;assert(host_party_queue(&a,member,sizeof(member)));host_party_frame();assert(dispatches==before+1&&!codec&&!host_party_scope());
 member[4]='1';assert(!host_party_queue(&a,member,sizeof(member)));member[4]='0';
 active=1;before=dispatches;assert(host_party_queue(&a,member,sizeof(member)));host_party_frame();assert(dispatches==before);active=0;
 memcpy(bad,packet,sizeof(bad));bad[4]='0';bad[at+4]^=1;assert(!host_party_validate(bad,n));
 memcpy(bad,packet,sizeof(bad));bad[4]='0';assert(host_party_queue(&a,bad,n));host_party_frame();assert(dispatches==before+1);
 /* Lobby report. */
 U32 s[10],base[10];host_party_stats(base);assert(base[4]>base[5]&&base[5]>=1&&base[6]==1&&!base[8]&&base[9]==1);
 enabled=0;now=777;assert(host_party_queue(&a,member,sizeof(member)));host_party_stats(s);
 assert(s[3]==base[3]+1&&s[0]==base[0]&&s[7]==777);enabled=1;
 assert(host_party_queue(&a,member,sizeof(member)));host_party_frame();host_party_stats(s);assert(s[6]==1&&s[0]==base[0]+1&&s[2]==base[2]+1);
 for(U32 i=0;i<12;++i){HostAdr o=a;o.ip+=1+i;assert(host_party_queue(&o,member,sizeof(member)));host_party_frame();}
 host_party_stats(s);assert(s[6]==8);
 *(U32*)member1=3;host_party_stats(s);assert(s[8]==1&&!s[9]);*(U32*)member1=0;
 /* Party packet watch: refused packets are counted, and no packet bytes or verbs are kept. */
 parse_failed=0;
 U8 binary[16]={255,255,255,255,'0','p',1,2,3,4,5,6,7,8,9,10},open_text[110];memset(open_text,'x',sizeof(open_text));memset(open_text,255,4);open_text[4]='2';
 U32 was_accepted=accepted;
 assert(host_party_queue(&a,binary,16));assert(host_party_queue(&a,binary,16));assert(host_party_queue(&a,open_text,sizeof(open_text)));
 assert(accepted==was_accepted&&parse_failed==3);host_party_report();
 assert(!strncmp(rej_text,"parse=3 full=",13)&&strstr(rej_text," dispatch=")&&strlen(rej_text)<64&&!packet_detail);
 /* A scope left behind by a native error is cleared at the next frame. */
 {int h=host_party_enter();assert(h&&host_party_scope());host_party_frame();assert(!host_party_scope());}
 /* No signed-in controller: the packet is dropped, not dispatched with -1. */
 {int before=dispatches;U32 failed=dispatch_failed;assert(host_party_queue(&a,member,sizeof(member)));no_controller=1;host_party_frame();no_controller=0;
  assert(dispatches==before&&dispatch_failed==failed+1&&!codec&&!host_party_scope());}
 /* Native out-of-band text commands have no terminator: accepted and dispatched with the NUL native readers expect. */
 {int before=dispatches,t=texts;U8 ps[12]={255,255,255,255};memcpy(ps+4,"0psack 7",8);
  assert(host_party_queue(&a,ps,12));host_party_frame();assert(dispatches==before+1&&texts==t+1&&!strcmp(token_text,"0psack 7"));
  U8 dis[8]={255,255,255,255,'0','d','i','s'};assert(host_party_queue(&a,dis,8));host_party_frame();assert(dispatches==before+2&&texts==t+2&&!strcmp(token_text,"0dis"));}
 puts("PASS: native text commands without a terminator, party packet counts, bounded PC join request, protocol/CRC gate, native main-thread dispatch, queue limits, session exit, host-only scope and NDIR serialization without native mutation");
}
