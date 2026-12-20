#include "endpoint.h"
extern volatile U32 active,stage,session_modes;
extern int saved_stats(int,U8*,int),saved_compress(const U8*,int,U8*,int);
extern void *OSGetCurrentThread(void);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern U8*gamer_exe_buffer(int);extern int gamer_exe_size(void);extern int pc_party_enabled;
int pc_compress(const U8*,int,U8*,int);
/* Dedicated upload scratch. Never write into GamerProfile/LiveStorage. */
static U8 converted[0xc400],own[849];
static void *owner;
static int depth,busy,stats_controller,compressed;
static U32 attempts;
static void stats_number(const char*k,U32 n){char b[16],t[12];int i=0,j=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName(k,b);}
#include "stats_layout.h"
static U32 be32(const U8*p){return (U32)p[0]<<24|(U32)p[1]<<16|(U32)p[2]<<8|p[3];}
#include "profile_plan.inc"
#include "profile_items.inc"
/* System Link uses the small offline DDL. Its shared payload fields have
   matching offsets, including the two weapon slots in all five classes. */
static int offline_to_pc(const U8*src,int length,U8*dst){
 if(!src||length!=848||be32(src+4)!=48||src[10]||src[11]!=2||src[12]!=0xbe||src[13]!=0xef)return 0;
 for(unsigned i=0;i<849;++i)dst[i]=0;
 dst[7]=49;dst[11]=2;dst[12]=0xbe;dst[13]=0xef;
 for(unsigned j=0;j<sizeof(profile_plan)/sizeof(*profile_plan);++j){
  const U32*span=profile_plan[j];
  if(span[0]+span[2]>6397||span[1]+span[2]>6406)return 0;
  for(U32 k=0;k<span[2];++k){
   U32 a=384+span[0]+k,b=384+span[1]+k;
   dst[b>>3]|=((src[a>>3]>>(a&7))&1u)<<(b&7);
  }
 }
 if(!(session_modes&16))profile_translate_classes(dst,3601,5,1);
 return 1;
}
/* Reset-style DDL header: no stale source checksum or dirty flags. */
static void stats_reset(U8*d,const StatsLayout*layout){
 for(U32 i=0;i<0xc400;++i)d[i]=0;
 d[7]=(U8)layout->pc_version;d[11]=2;d[12]=0xbe;d[13]=0xef;
}
/* PC LiveStats_ChecksumGamerStats: standard CRC32 over bytes 4..DDL size.
   The transport checksum is stored in the receiver's little-endian order. */
static void stats_crc(U8*d,U32 pc_bits){
 U32 crc=~0u;for(U32 i=4;i<(pc_bits+384+7)/8;++i){crc^=d[i];for(int j=0;j<8;++j)crc=(crc>>1)^(0xedb88320u&(0u-(crc&1)));}crc=~crc;
 for(int i=0;i<4;++i)d[i]=(U8)(crc>>(8*i));
}
/* PC, Android and Switch clients send the stats their host's mode reads. In a lobby they take the host's
   session mode from its party state (Com_SessionMode_ReadModes), as the Wii U's native party code does, so
   LiveStats_CompressStats sends System Link exeSettings to a System Link host and the online stats to an
   online one; a match joined in progress forces System Link (PC net_direct_client.cpp), so exeSettings.
   Two Wii U differences gave a knife with custom classes: its match joins force Private, not System Link,
   so they sent the online stats; and its online stats are never used in UNC, so their classes are blank,
   or there is no buffer at all and the native sender ships one chunk of nothing. So a match joined in
   progress sends exeSettings, and every blank online class gets the player's own System Link class, the
   one edited in UNC lobbies. A class the online stats do have is kept. */
enum {CLASS_BITS=420,OWN_CLASSES=3601,OWN_COUNT=5};
static int class_blank(const U8*d,U32 bit){
 unsigned p=profile_item((U8*)d,bit,0,0),s=profile_item((U8*)d,bit+111,0,0);
 return (!p||p==255)&&(!s||s==255);
}
static void copy_bits(U8*d,U32 to,const U8*s,U32 from,U32 n){
 for(U32 i=0;i<n;++i){U32 a=384+from+i,b=384+to+i;U8 m=(U8)(1u<<(b&7));d[b>>3]=(U8)((d[b>>3]&~m)|(((s[a>>3]>>(a&7))&1u)?m:0));}
}
static U32 fill_blank_classes(U8*d){
 static const U32 roots[]={361106,366645,369441},counts[]={10,5,5};
 U8*b=gamer_exe_buffer(stats_controller);
 if(!b||!offline_to_pc(b,gamer_exe_size(),own))return 0;
 U32 filled=0;
 for(U32 r=0;r<3;++r)for(U32 i=0;i<counts[r]&&i<OWN_COUNT;++i){
  U32 bit=roots[r]+i*CLASS_BITS,from=OWN_CLASSES+i*CLASS_BITS;
  if(class_blank(d,bit)&&!class_blank(own,from)){copy_bits(d,bit,own,from,CLASS_BITS);++filled;}
 }
 return filled;
}
static void stats_status(const char*base,U32 filled){
 char b[48];char*p=b;while(*base)*p++=*base++;
 if(filled){*p++='+';char t[12];int i=0;do{t[i++]=(char)('0'+filled%10);filled/=10;}while(filled);while(i)*p++=t[--i];base="_own_classes";while(*base)*p++=*base++;}
 *p=0;Dvar_SetFromStringByName("ub_stats_status",b);
}
/* LiveStats_CompressStats' chunk count for a compressed size: n / 1224 + 1. */
static int stats_chunks(int z){return (int)(((U32)(z>0?z:0)+0x4c8u)/0x4c8u);}
int pc_stats_convert(const U8*s,int length,U8*d){
 StatsLayout layout=stats_layout(session_modes);
 if(!s||!d||length!=0xc400)return 0;
 /* Reject overlapping output, including partial aliasing, before any writes. */
 __UINTPTR_TYPE__ a=(__UINTPTR_TYPE__)s,b=(__UINTPTR_TYPE__)d;
 if(a<=b ? b-a<0xc400 : a-b<0xc400)return 0;
 int empty=1;for(U32 i=0;i<0xc400;++i)if(s[i]){empty=0;break;}
 if(!empty&&(be32(s+4)!=layout.native_version||s[10]!=0||s[11]!=2||s[12]!=0xbe||s[13]!=0xef))return 0;
 for(U32 j=0;j<layout.count;++j){const U32*r=layout.spans[j];
  if(r[0]>layout.native_bits||r[2]>layout.native_bits-r[0]||r[1]>layout.pc_bits||r[2]>layout.pc_bits-r[1])return 0;
 }
 /* An entirely absent online profile gets a transport-only reset DDL244.
    Mirrors PC DDL_ResetBufferInternal, then its stats CRC finalization.
    Never repair a nonempty malformed buffer or write to saved storage. */
 stats_reset(d,&layout);
 for(U32 j=0;!empty&&j<layout.count;++j){
  U32 a=layout.spans[j][0]+384,b=layout.spans[j][1]+384,n=layout.spans[j][2];
  for(U32 i=0;i<n;++i)d[(b+i)>>3]|=((s[(a+i)>>3]>>((a+i)&7))&1)<<((b+i)&7);
 }
 if(!empty&&!(session_modes&16))profile_translate_online_classes(d,1);
 stats_crc(d,layout.pc_bits);
 return empty?2:1;
}
static void header_status(const char*key,const U8*b,int n){
 char d[33];const char*hex="0123456789abcdef";int c=b?(n<16?n:16):0;if(c<0)c=0;
 for(int i=0;i<c;++i){d[2*i]=hex[b[i]>>4];d[2*i+1]=hex[b[i]&15];}d[2*c]=0;Dvar_SetFromStringByName(key,d);
}
/* No online stats buffer at all: a reset DDL244, as for an empty one, with the player's own classes. */
static int online_from_own(U8*out,int capacity){
 busy=1;compressed=1;StatsLayout layout=stats_layout(session_modes);
 stats_reset(converted,&layout);U32 filled=fill_blank_classes(converted);stats_crc(converted,layout.pc_bits);
 Dvar_SetFromStringByName("ub_stats_source_header","");Dvar_SetFromStringByName("ub_stats_source_length","0");
 stats_status("missing_online_stats_244",filled);header_status("ub_stats_output_header",converted,16);
 int z=saved_compress(converted,0xc400,out,capacity);
 stats_number("ub_stats_compressed_bytes",z<0?0:(U32)z);busy=0;
 return stats_chunks(z);
}
int pc_stats(int controller,U8*out,int capacity){
 void*t=OSGetCurrentThread();int entered=active&&stage==2&&(!depth||owner==t);
 if(entered){owner=t;++depth;stats_controller=controller;compressed=0;stats_number("ub_stats_compress_calls",++attempts);Dvar_SetFromStringByName("ub_stats_status","native_stats_sender_entered");}
 int mp=!(session_modes&16),r;
 /* PC prepares a match joined in progress as System Link in both modes (NetDirect_PrepareMatchSession). */
 U8*exe=entered&&!pc_party_enabled?gamer_exe_buffer(controller):0;int exe_size=exe?gamer_exe_size():0;
 if(exe&&exe_size>0){
  /* A match joined in progress: System Link stats, as PC clients send, Multiplayer and Zombies. */
  r=stats_chunks(pc_compress(exe,exe_size,out,capacity));
 }else{
  r=saved_stats(controller,out,capacity);
  if(entered&&mp&&!compressed&&!(session_modes&2))r=online_from_own(out,capacity);
 }
 if(entered){--depth;stats_number("ub_stats_chunk_count",(U32)r);}
 return r;
}
int pc_compress(const U8*source,int length,U8*out,int capacity){
 if(active&&stage==2&&depth&&owner==OSGetCurrentThread()&&!busy){
  busy=1;compressed=1;
  /* Header metadata only: no profile payload, names, PIN or tickets. */
  char diagnostic[96];const char*hex="0123456789abcdef";int count=source?(length<16?length:16):0;
  if(count<0)count=0;for(int i=0;i<count;++i){diagnostic[2*i]=hex[source[i]>>4];diagnostic[2*i+1]=hex[source[i]&15];}diagnostic[2*count]=0;
  Dvar_SetFromStringByName("ub_stats_source_header",diagnostic);
  char digits[12];unsigned int size=length<0?0:(unsigned int)length;int k=0,j=0;do{digits[k++]=(char)('0'+size%10);size/=10;}while(size);while(k)diagnostic[j++]=digits[--k];diagnostic[j]=0;
  Dvar_SetFromStringByName("ub_stats_source_length",diagnostic);
  U32 nonzero=0;if(source&&(length==0xc400||length==848))for(int i=0;i<length;++i)nonzero+=source[i]!=0;
  stats_number("ub_stats_source_nonzero",nonzero);
  Dvar_SetFromStringByName("ub_stats_output_header","");
  Dvar_SetFromStringByName("ub_stats_compressed_bytes","");
  int offline=offline_to_pc(source,length,converted);
  int conversion=offline?1:pc_stats_convert(source,length,converted);
  if(conversion){
   U32 filled=0;
   if(!offline&&!(session_modes&16)){filled=fill_blank_classes(converted);if(filled)stats_crc(converted,stats_layout(session_modes).pc_bits);}
   stats_status(offline?"converted_offline_profile_48_to_49":(session_modes&16)?(conversion==2?"empty_profile_reset_54":"converted_50_to_54"):(conversion==2?"empty_profile_reset_244":"converted_239_to_244"),filled);
   for(int i=0;i<16;++i){diagnostic[2*i]=hex[converted[i]>>4];diagnostic[2*i+1]=hex[converted[i]&15];}diagnostic[32]=0;
   Dvar_SetFromStringByName("ub_stats_output_header",diagnostic);
   int r=saved_compress(converted,offline?849:length,out,capacity);
   stats_number("ub_stats_compressed_bytes",r<0?0:(U32)r);busy=0;return r;
  }
  Dvar_SetFromStringByName("ub_stats_status","unsupported_stats_header");busy=0;
 }
 return saved_compress(source,length,out,capacity);
}
