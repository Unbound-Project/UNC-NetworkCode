#include "host_runtime.h"

extern int pc_voice_receive(const HostAdr*,const U8*,U32);
typedef struct {unsigned short family,port;U8 address[4],padding[8];} Sock;
extern int OSDynLoad_Acquire(const char*,U32*),OSDynLoad_FindExport(U32,int,const char*,void*);
extern void OSDynLoad_Release(U32);
extern int checksum_copy(U8*,const U8*,int);
extern int host_index_receive(U32,unsigned short,const U8*,U32);
extern int host_index_polling(void);
static U32 net;static int fd=-1;
static int(*socket_error)(void);
extern void Dvar_SetFromStringByName(const char*,const char*);extern int Sys_IsMainThread(void);
static void wire_number(const char*k,int v){char b[24],r[12];int i=0,j=0;U32 n=v<0?0u-(U32)v:(U32)v;if(v<0)b[j++]='-';do{r[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)b[j++]=r[--i];b[j]=0;Dvar_SetFromStringByName(k,b);}
static U32 send_errors,send_ok;
static int(*open_socket)(int,int,int),(*close_socket)(int),(*bind_socket)(int,const void*,int);
static int(*send_packet)(int,const void*,int,int,const void*,int),(*read_packet)(int,void*,int,int,void*,int*);
static int(*netconf_init_fn)(void);
static int(*assigned_address)(unsigned short,U32*);
static int sym(const char*n,void*p){return !OSDynLoad_FindExport(net,0,n,p);}
int host_socket_open(void){
 if(fd>=0)return 1;
 if(OSDynLoad_Acquire("nsysnet.rpl",&net))return 0;
 if(!sym("socket",&open_socket)||!sym("socketclose",&close_socket)||!sym("bind",&bind_socket)||!sym("sendto",&send_packet)||!sym("recvfrom",&read_packet))goto fail;
 sym("socketlasterr",&socket_error);
 /* Optional: discovery failure must not break the existing host socket. */
 if(sym("netconf_init",&netconf_init_fn)&&netconf_init_fn()>=0)
  sym("netconf_get_assigned_address",&assigned_address);
 int s=open_socket(2,2,17);if(s<0)goto fail;
 Sock local={0};local.family=2;local.port=4976;
 if(bind_socket(s,&local,sizeof(local))<0){close_socket(s);goto fail;}
 __atomic_store_n(&fd,s,__ATOMIC_RELEASE);return 1;
 fail:if(net)OSDynLoad_Release(net);net=0;return 0;
}
U32 host_lan_ip(void){
 if(!assigned_address)return 0;
 for(unsigned short interface=0;interface<2;++interface){U32 ip=0;
  if(assigned_address(interface,&ip))continue;
  /* UNC's laddr is only for same-router private IPv4 destinations. */
  if((ip>>24)==10||(ip&0xfff00000u)==0xac100000u||(ip&0xffff0000u)==0xc0a80000u)return ip;
 }
 return 0;
}
/* Retain the socket across maps. Closing it on the main thread while the
   server is reading could reuse the descriptor for an unrelated subsystem. */
int host_raw_send(U32 ip,unsigned short port,const void*b,int n){
 int s=__atomic_load_n(&fd,__ATOMIC_ACQUIRE);if(s<0||n<1||n>1400)return 0;
 Sock a={0};a.family=2;a.port=port;for(int i=0;i<4;++i)a.address[i]=(U8)(ip>>(24-i*8));
 int result=send_packet(s,b,n,0x20,&a,sizeof(a));
 int error=result<0&&socket_error?socket_error():0;
 if(result==n){__atomic_fetch_add(&send_ok,1,__ATOMIC_RELAXED);return 1;}
 __atomic_fetch_add(&send_errors,1,__ATOMIC_RELAXED);
 /* Snapshot jobs send from worker threads; setting or registering a dvar there can race the main thread. */
 if(!Sys_IsMainThread())return 0;
 wire_number("ub_host_send_fd",s);wire_number("ub_host_send_result",result);wire_number("ub_host_send_error",error);
 wire_number("ub_host_send_size",n);wire_number("ub_host_send_port",port);
 wire_number("ub_host_send_failed",send_errors);wire_number("ub_host_send_ok",send_ok);return 0;
}
/* A UNC peer's getinfo gets what a PC host gives a direct query (sv_main.cpp SVC_Info, NOT RETAIL): no
   session key, session id or host address, which are System Link's and not the internet's, and the ZM
   start location. Without it a PC or Android joiner keeps a stale ui_zm_mapstartlocation, runs another
   start location's scripts and drops with EXE_CLIENT_FIELD_MISMATCH. 0 sends the packet unchanged. */
extern char host_zm_location[];extern volatile U32 session_modes;
static int info_dropped(const U8*k,int n){
 static const char*const keys[]={"seckey","secid","hostaddr","zmlocation"};
 for(int i=0;i<4;++i){const char*s=keys[i];int j=0;while(j<n&&s[j]&&s[j]==(char)k[j])++j;if(j==n&&!s[j])return 1;}
 return 0;
}
static int host_info_rewrite(const U8*in,int n,U8*out,int cap,const char*location){
 static const char head[]="\xff\xff\xff\xffinfoResponse\n";
 int h=(int)sizeof(head)-1;if(n<=h||cap<h)return 0;
 for(int i=0;i<h;++i)if(in[i]!=(U8)head[i])return 0;
 int nul=!in[n-1],end=n-nul,o=h,p=h;
 for(int i=0;i<h;++i)out[i]=in[i];
 while(p<end){
  if(in[p]!='\\')return 0;
  int k=p+1,ke=k;while(ke<end&&in[ke]!='\\')++ke;
  if(ke>=end)return 0;
  int ve=ke+1;while(ve<end&&in[ve]!='\\')++ve;
  if(!info_dropped(in+k,ke-k)){if(o+ve-p>cap)return 0;for(int i=p;i<ve;++i)out[o++]=in[i];}
  p=ve;
 }
 if(location&&*location){
  static const char key[]="\\zmlocation\\";int ln=0;while(location[ln])++ln;
  if(o+(int)sizeof(key)-1+ln>cap)return 0;
  for(int i=0;i<(int)sizeof(key)-1;++i)out[o++]=(U8)key[i];
  for(int i=0;i<ln;++i)out[o++]=(U8)location[i];
 }
 if(nul){if(o>=cap)return 0;out[o++]=0;}
 return o;
}
int host_socket_send(int source,int n,const void*b,const HostAdr*a){
 if((!host_enabled()&&!host_party_enabled())||!host_remote(a)||source<0||source>4||a->netid>4||n<0||n>1259)return 0;
 U8 info[1259];int rewritten=host_info_rewrite((const U8*)b,n,info,(int)sizeof(info),(session_modes&16)?host_zm_location:0);
 if(rewritten){b=info;n=rewritten;}
 U8 out[1264];out[0]=0x57;out[1]=4;out[2]=(U8)(a->netid<<4|source);
 int sum=checksum_copy(out+3,b,n);if((short)sum==-1)return 0;
 out[n+3]=(U8)sum;out[n+4]=(U8)((U32)sum>>8);
 int sent=host_raw_send(a->ip,a->port,out,n+5);return sent;
}
U32 host_lobby_ignored;
static int get_locked(HostAdr*a,HostMsg*m){
 int s=__atomic_load_n(&fd,__ATOMIC_ACQUIRE);if(s<0||(!host_enabled()&&!host_index_polling()))return 0;
 for(int i=0;i<8;++i){
  U8 in[1401],checked[1264];Sock source={0};int z=sizeof(source);
  int n=read_packet(s,in,sizeof(in),0x20,&source,&z);if(n<=0)return 0;
  if(z!=sizeof(source)||source.family!=2||n>1400)continue;
  U32 ip=(U32)source.address[0]<<24|(U32)source.address[1]<<16|(U32)source.address[2]<<8|source.address[3];
  if(host_index_receive(ip,source.port,in,(U32)n))continue;
  /* Lobby publishing must receive cookies/pings without enabling the match
     codec or passing PC party traffic into an unadapted native party host. */
  if(n<9||n>1264||in[0]!=0x57||in[1]!=4||(in[2]>>4)>4||(in[2]&15)>3)continue;
  int sum=checksum_copy(checked,in+3,n-5);
  if((short)sum==-1||(U8)sum!=in[n-2]||(U8)((U32)sum>>8)!=in[n-1])continue;
  HostAdr voice_from={ip,source.port,0x5548,3,(U32)(in[2]&15),0x457,0x4f53};
  if(host_party_queue(&voice_from,in+3,(U32)n-5))continue;
  if(pc_voice_receive(&voice_from,in+3,(U32)n-5))continue;
  if(!host_enabled()){++host_lobby_ignored;continue;}
  if((in[2]>>4)!=4)continue;
  U32*w=(U32*)m;U8*out=*(U8**)(m->bytes+8);if(!out||(U32)n-5>w[4])continue;
  for(int j=0;j<n-5;++j)out[j]=in[j+3];
  *a=(HostAdr){ip,source.port,0x5548,3,(U32)(in[2]&15),0x457,0x4f53};
  w[0]=0;w[5]=(U32)n-5;w[6]=w[7]=w[8]=0;w[11]=4;return 1;
 }
 return 0;
}
int host_socket_get(HostAdr*a,HostMsg*m){
 static U32 reading;if(__atomic_exchange_n(&reading,1,__ATOMIC_ACQUIRE))return 0;
 int result=get_locked(a,m);__atomic_store_n(&reading,0,__ATOMIC_RELEASE);return result;
}
void host_index_poll(void){
 if(host_enabled()||!host_index_polling())return;
 HostAdr a;HostMsg m={0};U8 b[1400];*(U8**)(m.bytes+8)=b;((U32*)&m)[4]=sizeof(b);
 (void)host_socket_get(&a,&m);
}
