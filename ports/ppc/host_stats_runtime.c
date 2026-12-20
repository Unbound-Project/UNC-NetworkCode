#include "host_runtime.h"
extern volatile U32 session_modes;
extern void saved_host_stats(const HostAdr*,HostMsg*),native_drop(U8*,const char*,int);
extern U8*native_find_client(const HostAdr*,int);
extern int saved_settings_decompress(const U8*,int,U8*,int);
extern int host_stats_reset_empty(const U8*,U32,U8*,U32);
extern int host_profile_from_pc(const U8*,U32,U8*,U32);
extern const char*host_stats_validate(const U8*,U32);
extern void Dvar_SetFromStringByName(const char*,const char*),pc_log_write(void);
extern int host_stats_from_pc(const U8*,U32,const U8*,U8*,U32);
extern U32 native_stats_checksum(const U8*,int),host_server_time;
extern void native_purchased(U8*,U8*),native_attachments(U8*,U8*,U32),native_bonus(U8*,U8*,U32);
extern void native_oob(int,const HostAdr*,const char*);
static U8 pc[0xc400],converted[0xc400],defaults[0xc400];
static U32 rejected,converted_count,fallbacks;
static void number(const char*k,int v){char b[24],t[12];int j=0,n=0;U32 x=v<0?0u-(U32)v:(U32)v;if(v<0)b[j++]='-';do{t[n++]=(char)('0'+x%10);x/=10;}while(x);while(n)b[j++]=t[--n];b[j]=0;Dvar_SetFromStringByName(k,b);}
static void report(const char*s,int failed){
 if(failed)++rejected;
 Dvar_SetFromStringByName("ub_host_stats_status",s);
 number("ub_host_stats_rejected",rejected);number("ub_host_stats_converted",converted_count);
 /* Bound malformed-packet disk traffic; conversion failures/successes record
    immediately before drop/ack, including once the startup log budget ends. */
 if(!failed||rejected<=8)pc_log_write();
}
extern U8*host_clients;
extern void saved_host_stat_changes(int),saved_host_stat_upload(int);
static int remote_slot(int slot){return host_enabled()&&host_clients&&slot>=0&&slot<18&&host_remote((HostAdr*)(host_clients+(U32)slot*0x4e100+0x28));}
/* This gameplay prototype accepts PC loadouts, but does not persist progression.
   Native byte-offset stat patches cannot be applied to a PC DDL buffer. */
void host_stat_changes(int slot){if(!remote_slot(slot))saved_host_stat_changes(slot);}
void host_stat_upload(int slot){if(!remote_slot(slot))saved_host_stat_upload(slot);}
static char*decimal64(char*p,unsigned long long n){char b[24];int i=0;do{b[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)*p++=b[--i];*p=0;return p;}
static void reply(const HostAdr*a,unsigned long long missing){char b[64];const char*s="statresponse ";int i=0;while(*s)b[i++]=*s++;decimal64(b+i,missing);native_oob(4,a,b);}
/* F111: a PC host never turns a player away for what their stats hold. Its SV_ReceiveStats only checks that the DDL
   version is not newer than its own (Game/Server/Executable/server_sv_stats.cpp in the PC tree). Until F110 this host
   dropped the player on six checks ("UNC: unsupported or invalid PC stats; see SD diagnostics"). Stats it cannot read
   are now replaced by a fresh set made for that player only, and the player stays:
     Zombies       empty Zombies stats (version 50), with the native checksum
     Multiplayer   an empty profile (version 48, default classes), or empty online stats (239, with the checksum) when
                   the upload was online-shaped (PC version 244)
   The reason goes to the support log (ub_host_stats_fallback_reason, ub_host_stats_fallbacks). Nothing of the host's
   own profile is copied, and no persistent player data is written. Returns 0 only when the native checksum fails. */
static int fresh_stats(U8*out,int profile){
 for(U32 i=0;i<0xc400;++i)out[i]=0;
 out[11]=2;out[12]=0xbe;out[13]=0xef;
 if(session_modes&16){out[7]=50;profile=0;}
 else out[7]=profile?48:239;
 if(!profile){U32 crc=native_stats_checksum(out,0xc400);if(!crc)return 0;*(U32*)out=crc;}
 return 1;
}
/* Finished native stats into the client's buffer: unlock tables rebuilt from them, every packet marked received. */
static void accept_stats(U8*c,const U8*stats){
 U8*buffer=c+0x40294;for(U32 i=0;i<0xc400;++i)buffer[i]=stats[i];
 U8*unlocks=c+0x4c694;for(U32 i=0;i<0x19b4;++i)unlocks[i]=0;
 if(!(session_modes&16)){native_purchased(buffer,unlocks);native_attachments(buffer,unlocks+0x20,256);native_bonus(buffer,unlocks+0x120,10);}
 *(U32*)(c+0x4e048)=0x1ff;*(U32*)(c+0x4e04c)=~0u;
}
static void fell_back(const char*reason){
 ++fallbacks;Dvar_SetFromStringByName("ub_host_stats_fallback_reason",reason);number("ub_host_stats_fallbacks",(int)fallbacks);
}
static void receive_locked(const HostAdr*a,HostMsg*m){
 if(!host_scope()){saved_host_stats(a,m);return;}
 U32*w=(U32*)m;const U8*b=*(const U8**)(m->bytes+8);U32 at=w[7],size=w[5];
 if(w[0]||w[6]||!b||size>1400||at>size||size-at<4){report("invalid_packet_header",1);return;}
 /* PC (unlike Xenon) carries a little-endian qport before packet/count. */
 /* Netchan_Init stores (int)(short)qport and connect userinfo carries that
    signed decimal. Match MSG_ReadShort's sign extension for native lookup. */
 int qport=(int)(short)((U32)b[at]|(U32)b[at+1]<<8);at+=2;
 number("ub_host_stats_qport",qport);number("ub_host_stats_read_offset",at-2);
 U8*c=native_find_client(a,qport);
 if(!c){report("no_client_for_signed_qport",1);return;}
 if(!host_remote((HostAdr*)(c+0x28))){report("client_missing_unc_marker",1);return;}
 U32 index=b[at++],count=b[at++];
 number("ub_host_stats_qport",qport);number("ub_host_stats_index",index);number("ub_host_stats_count",count);number("ub_host_stats_chunk",size-at);
 if(!count||count>41||index>=count){report("invalid_packet_count",1);return;}
 U32 offset=index*1224,chunk=0xc400-offset;if(chunk>1224)chunk=1224;
 /* F111: a packet that carries more than its chunk is read as the PC host reads it (MSG_ReadData of the chunk); only
    a short one is refused. */
 if(size-at<chunk){report("invalid_chunk_length",1);return;}
 unsigned long long have=(unsigned long long)*(U32*)(c+0x4e048)<<32|*(U32*)(c+0x4e04c);
 unsigned long long mask=(1ull<<count)-1;
 if(have==0x1ffffffffffull){reply(a,0);return;}
 U8*buffer=c+0x40294;for(U32 i=0;i<chunk;++i)buffer[offset+i]=b[at+i];
 have|=1ull<<index;*(U32*)(c+0x4e048)=(U32)(have>>32);*(U32*)(c+0x4e04c)=(U32)have;
 *(U32*)(c+0x55e0)=host_server_time;*(U32*)(c+0x4e044)=0;
 if((have&mask)!=mask){reply(a,mask&~have);return;}
 /* Zero scratch so failed/short decompression cannot reuse a previous peer. */
 for(U32 i=0;i<0xc400;++i)pc[i]=0;
 int inflated=saved_settings_decompress(buffer,(int)(count*1224>0xc400?0xc400:count*1224),pc,0xc400);
 number("ub_host_stats_inflated",inflated);
 U32 nonzero=0;for(int i=0;i<inflated&&i<0xc400;++i)if(pc[i])++nonzero;
 number("ub_host_stats_nonzero",nonzero);
 char header_text[33];const char*hex="0123456789abcdef";
 for(int i=0;i<16;++i){U8 v=inflated>i?pc[i]:0;header_text[2*i]=hex[v>>4];header_text[2*i+1]=hex[v&15];}header_text[32]=0;
 Dvar_SetFromStringByName("ub_host_stats_header",header_text);
 U32 version=inflated>=8?((U32)pc[4]<<24|(U32)pc[5]<<16|(U32)pc[6]<<8|pc[7]):0;
 number("ub_host_stats_version",version);number("ub_host_stats_native_version",0);
 int empty=inflated==0xc400&&!nonzero&&host_stats_reset_empty(pc,(U32)inflated,converted,0xc400);
 Dvar_SetFromStringByName("ub_host_stats_empty_fallback",empty?"1":"0");
 const char*error=inflated<=0||inflated>0xc400?"decompression_failed":(empty?0:host_stats_validate(pc,(U32)inflated));
 defaults[7]=(session_modes&16)?50:239;defaults[11]=2;defaults[12]=0xbe;defaults[13]=0xef;
 int offline=version==49;
 if(!error&&!empty&&!(offline?host_profile_from_pc(pc,(U32)inflated,converted,0xc400):host_stats_from_pc(pc,(U32)inflated,defaults,converted,0xc400)))error="conversion_failed";
 if(!error){
  number("ub_host_stats_native_version",(session_modes&16)?50:(offline?48:239));
  if(!offline||(session_modes&16)){
   U32 crc=native_stats_checksum(converted,0xc400);
   if(!crc)error="native_stats_checksum_failed";else *(U32*)converted=crc;
  }
 }
 /* F111: unreadable stats no longer cost the player their place (fresh_stats above). */
 int fresh=error!=0;
 if(fresh){
  if(!fresh_stats(converted,version!=244)){
   report(error,1);native_drop(c,"UNC: invalid native stats checksum; see SD diagnostics",1);return;
  }
  fell_back(error);number("ub_host_stats_native_version",converted[7]);
 }
 accept_stats(c,converted);++converted_count;
 report(fresh?"fresh_stats_for_unreadable_pc_stats":(empty?"initialized_empty_pc_stats":(offline?((session_modes&16)?"initialized_zm_stats_from_pc_profile":"converted_profile_49_to_48"):((session_modes&16)?"converted_stats_54_to_50":"converted_stats_244_to_239"))),0);reply(a,0);
}

void host_receive_stats(const HostAdr*a,HostMsg*m){
 if(!host_scope()){saved_host_stats(a,m);return;}static U32 busy;if(__atomic_exchange_n(&busy,1,__ATOMIC_ACQUIRE))return;receive_locked(a,m);__atomic_store_n(&busy,0,__ATOMIC_RELEASE);
}

/* F111: SV_SendClientGameState drops a client whose stats are not all here (EXE_NEEDSTATS, 0x024639e0). A PC player
   whose upload never completed on this host gets the same fresh set instead, before the game state is built. Called by
   host_gamestate for a remote UNC client only; a client with complete stats is left alone. */
void host_stats_ensure(U8*c){
 static U8 fresh[0xc400];static U32 busy;
 if(!c||(*(U32*)(c+0x4e048)==0x1ff&&*(U32*)(c+0x4e04c)==~0u))return;
 if(__atomic_exchange_n(&busy,1,__ATOMIC_ACQUIRE))return;
 if(fresh_stats(fresh,1)){accept_stats(c,fresh);fell_back("incomplete_at_gamestate");report("fresh_stats_at_gamestate",0);}
 __atomic_store_n(&busy,0,__ATOMIC_RELEASE);
}
