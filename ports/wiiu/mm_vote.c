#include "mm_catalog.h"
#include "host_runtime.h"
extern U8 native_lobby[];extern volatile U32 active;extern U32 pc_party_enabled;
extern HostAdr peer;
extern U32 unc_mm_generation(void);extern const MMPlaylist*unc_mm_pool(void);extern const char*unc_mm_revision(void);
extern int mm_vote_enabled(U8*),mm_vote_indices(U8*,int*,int*),native_party_in(void*),native_party_host(void*),mm_packet_from_host(U8*,const HostAdr*);
extern void saved_mm_vote_write(U8*,int,HostMsg*),saved_mm_vote_done(U8*,int,HostMsg*,const HostAdr*),native_data(HostMsg*,const void*,int),Dvar_SetFromStringByName(const char*,const char*);
static U32 generation;static int state=-1,previous,next;
static U32 word(const void*p,U32 o){return *(const U32*)((const U8*)p+o);}
static int tokens(const char*s){int n=*s?1:0;while(*s)if(*s++==',')++n;return n;}
static int entries(void){const MMPlaylist*p=unc_mm_pool();return tokens(p->maps)*tokens(p->modes);}
static void revision(U8*out){const char*s=unc_mm_revision();for(int i=0;i<16;++i)out[i]=*s?(U8)s[i]:'0';}
static void reset(void){if(generation!=unc_mm_generation()){generation=unc_mm_generation();state=-1;}}
int mm_vote_remote(int*a,int*b){reset();if(state==1){*a=previous;*b=next;}return state;}
/* Versioned, byte-aligned trailer at native member-list EOF. Index space stays
 * original catalog map*modeCount+mode, never the native 8-bit history ring. */
void mm_vote_write(U8*p,int client,HostMsg*m){
 saved_mm_vote_write(p,client,m);
 int a,b,n=entries();if(!host_party_enabled()||!mm_vote_indices(p,&a,&b)||n<=0||n>2048||a<0||b<0||a>=n||b>=n||word(m,0))return;
 U32 size=word(m,0x14),cap=word(m,0x10);if(size>cap||cap-size<24){*(U32*)m=1;return;}
 U8 t[24]={'U','C','V','1'};revision(t+4);t[20]=(U8)a;t[21]=(U8)(a>>8);t[22]=(U8)b;t[23]=(U8)(b>>8);native_data(m,t,24);
 Dvar_SetFromStringByName("ub_mm_vote_wire","host_UCV1");
}
void mm_vote_done(U8*p,int controller,HostMsg*m,const HostAdr*from){
 if(active&&pc_party_enabled&&mm_vote_enabled(p)&&!native_party_host(p)&&native_party_in(p)&&from&&from->ip==peer.ip&&from->port==peer.port&&mm_packet_from_host(p,from)){
  reset();state=-1;U32 size=word(m,0x14),at=word(m,0x1c);int n=entries();
  if(!word(m,0)&&at<=size){
   U32 remaining=size-at;const U8*data=*(U8**)(m->bytes+8);U8 rev[16];revision(rev);
   if(!remaining)state=0;
   else if(data&&remaining==24&&n>0&&n<=2048){const U8*t=data+at;int ok=t[0]=='U'&&t[1]=='C'&&t[2]=='V'&&t[3]=='1';for(int i=0;i<16;++i)ok&=t[4+i]==rev[i];int a=t[20]|(int)t[21]<<8,b=t[22]|(int)t[23]<<8;if(ok&&a<n&&b<n){previous=a;next=b;state=1;}}
   *(U32*)(m->bytes+0x1c)=size;
  }
  Dvar_SetFromStringByName("ub_mm_vote_wire",state==1?"host_candidates":state==0?"legacy_host":"invalid_candidates");
 }
 saved_mm_vote_done(p,controller,m,from);
}
