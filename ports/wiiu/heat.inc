/* User explicitly authorized returning UNC's address-validation cookie to
 * 129.80.133.88:20800 for the shared heatmap on 27 October 2026. This uses the
 * existing indexer endpoint/socket. unc_receive validates the sender first. */
static U8 heat_cells[648];
static U32 heat_generation,heat_received,heat_sent,heat_tries,heat_lifetime=900000;
static int heat_valid,heat_waiting,heat_has_sent;
extern U32 native_utc(void);
static void heat_reset(void){heat_generation=heat_received=heat_sent=heat_tries=0;heat_valid=heat_waiting=heat_has_sent=0;for(int i=0;i<648;++i)heat_cells[i]=0;}
static void heat_send(void){
 char b[48];char*p=text(b,"T6IX1 heatmap ");text(p,*cookie?cookie:"-");
 pc_index_send(ix_ip,ix_port,b,(int)len(b));heat_sent=Sys_Milliseconds();heat_has_sent=heat_waiting=1;++heat_tries;
}
static void heat_tick(void){
 U32 now=Sys_Milliseconds();
 if(ix_ip&&(!heat_valid||now-heat_received>=heat_lifetime)&&(!heat_has_sent||now-heat_sent>=(heat_tries<3?3000u:60000u)))heat_send();
}
static int heat_hex(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
static int heat_uint(const char*s,U32*out){U32 n=0;if(!*s)return 0;for(;*s;++s){if(*s<'0'||*s>'9'||n>429496729u||(n==429496729u&&*s>'5'))return 0;n=n*10+(U32)(*s-'0');}*out=n;return 1;}
static void heat_take(char**w,int n,const char*body){
 U32 gen,ttl,available,located;U8 next[648];
 if(!heat_waiting||n!=6||!heat_uint(w[2],&gen)||!num(w[3],&ttl)||ttl!=900||!num(w[4],&available)||available>1||!num(w[5],&located)||located>10000000||len(body)!=1296)return;
 for(int i=0;i<648;++i){int a=heat_hex(body[i*2]),b=heat_hex(body[i*2+1]);if(a<0||b<0)return;next[i]=(U8)((a<<4)|b);}
 if(!available||!gen){heat_waiting=0;heat_tries=3;return;}
 if(heat_valid&&gen<heat_generation)return;
 U32 utc=native_utc(),remaining=30;
 if(utc>=gen&&utc-gen<900)remaining=900-(utc-gen);
 if(remaining<30)remaining=30;
 for(int i=0;i<648;++i)heat_cells[i]=next[i];heat_generation=gen;heat_received=Sys_Milliseconds();heat_lifetime=remaining*1000;heat_valid=1;heat_waiting=0;heat_tries=0;
 setnum("ub_unc_heatmap_generation",gen);Dvar_SetFromStringByName("ub_unc_heatmap_status","cached");
}
int unc_heatmap_get(U8*out,U32*generation){if(!heat_valid)return 0;for(int i=0;i<648;++i)out[i]=heat_cells[i];*generation=heat_generation;return Sys_Milliseconds()-heat_received>=heat_lifetime?2:1;}
