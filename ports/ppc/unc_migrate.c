/* F148 private-LAN migration follower. A Windows donor supplies roster entries,
 * one reconnect secret, a proposal and its commit over the joined game's
 * reliable command stream. Keep the committed voter active while authenticating
 * a replacement. Each roster has its own session, HMAC key, probes, clocks,
 * ballot and reconnect token. No native checkpoints or successor capability.
 *
 * Wire reference: net_direct_standby.inc at 0706af4f, protocol 2.
 * Engine changes are confined to unc_migrate_game.c between client frames. */
#include "unc_migrate.h"

enum{MIG_SLOTS=18,MIG_HELLO_MS=500,MIG_SEEN_MS=5500,MIG_VOTE_AFTER_MS=1400,MIG_ELECTION_MS=45000,MIG_CLAIM_MS=10000,
     MIG_PROBE_MS=10000,MIG_PROBE_REPLY_MS=1000,MIG_HEARD_MS=30000,MIG_REACH_MS=1000,MIG_PROOF_MS=60000,MIG_HEAD=48,MIG_TAG_BYTES=16,MIG_CHUNK=1024};
enum{MIG_OP_HELLO,MIG_OP_CHUNK,MIG_OP_ACK,MIG_OP_OFFER,MIG_OP_VOTE,MIG_OP_READY,MIG_OP_ECHO,MIG_OP_RETIRE,MIG_OP_REACH,MIG_OP_CLAIM};
typedef struct{U64 xuid;U32 ip,port;U8 family,role,have;}MigSlot;

#include "unc_mig_crypto.h"
static int word_is(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
/* decimal digits only, no sign, no more than fits 32 bits */
static int number(const char*s,U32*out){
 U32 v=0;int n=0;
 if(!s||!*s)return 0;
 for(;*s;++s,++n){if(*s<'0'||*s>'9'||n>=10)return 0;U32 d=(U32)(*s-'0');if(v>(0xffffffffu-d)/10)return 0;v=v*10+d;}
 *out=v;return 1;
}
static int nibble(char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:c>='A'&&c<='F'?c-'A'+10:-1;}
/* exactly `bytes` bytes as 2*bytes hex digits, in the order written */
static int hex_bytes(const char*s,U8*out,int bytes){
 if(!s)return 0;
 for(int i=0;i<bytes;++i){int a=nibble(s[2*i]),b=a<0?-1:nibble(s[2*i+1]);if(b<0)return 0;out[i]=(U8)(a<<4|b);}
 return !s[2*bytes];
}
/* a hex number of `least` to `most` digits */
static int hex_number(const char*s,int least,int most,U64*out){
 U64 v=0;int n=0;
 if(!s)return 0;
 for(;s[n];++n){int d=nibble(s[n]);if(d<0||n>=most)return 0;v=v<<4|(U64)d;}
 if(n<least)return 0;
 *out=v;return 1;
}
static int ipv4(const char*s,U32*out){
 U32 v=0;
 if(!s)return 0;
 for(int part=0;part<4;++part){
  U32 b=0;int n=0;
  for(;*s>='0'&&*s<='9';++s,++n){b=b*10+(U32)(*s-'0');if(n>=3||b>255)return 0;}
  if(!n||*s!=(part<3?'.':0))return 0;
  if(part<3)++s;
  v=v<<8|b;
 }
 *out=v;return 1;
}
static int bits(U32 m){int n=0;for(;m;m&=m-1)++n;return n;}
static char*put(char*p,const char*s){while(*s)*p++=*s++;return p;}
static char*put_number(char*p,U32 v){char t[12];int n=0;do{t[n++]=(char)('0'+v%10);v/=10;}while(v);while(n)*p++=t[--n];return p;}

/* ---- the state ---- */
typedef struct {
 U32 epoch, mask, entries, bad;
 int host, self, open;
 U8 session[8], key[16];
 MigSlot slot[MIG_SLOTS];
} Roster;
typedef struct { U32 seen, probe_at, probe_token, probe_sent, heard, replied, ping_token, ping_at, rtt; int vote; } Peer;
typedef struct { U32 election, mask, count; U8 order[MIG_SLOTS]; int have, committed; } Plan;
typedef struct {
 U32 last_host, since, claim_at, ready_at, next_control, next_reach, sequence;
 int state, offered, vote, ready, handed, planned;
} Election;
typedef struct {
 Roster roster;
 Plan plan;
 Election run;
 Peer peers[MIG_SLOTS];
 U8 token[16];
 int have_token;
} Migration;

/* Exchanging indices avoids copying both full contexts on every datagram. */
static Migration sessions[2];
static unsigned current_index;
#define CURRENT (sessions[current_index])
#define REPLACEMENT (sessions[current_index ^ 1u])
static Roster pending;          /* incomplete reliable command batch, never used for I/O */
/* Keep this high-water mark even after Retire. Packet reordering cannot revive
 * an old bootstrap while the same game connection is still in use. */
static struct { U32 epoch; int host,self; MigSlot donor,local; U8 session[8]; } binding;
static struct { Roster roster; U32 election,mask,until,next; int vote,on; } old;
volatile U32 mig_status[8];
enum{ST_STATE=MIG_ST_STATE,ST_LAST=MIG_ST_LAST,ST_LAST_KIND=MIG_ST_LAST_KIND,ST_TAKEN=MIG_ST_TAKEN,ST_REFUSED=MIG_ST_REFUSED,ST_EPOCH=MIG_ST_EPOCH,ST_ELECTION=MIG_ST_ELECTION,ST_VOTERS=MIG_ST_VOTERS};

static void clear_bytes(void*p,U32 n){U8*b=p;for(U32 i=0;i<n;++i)b[i]=0;}
static int refused(int why,int kind){mig_status[ST_LAST]=(U32)why;mig_status[ST_LAST_KIND]=(U32)kind;return why;}
static void sync_status(void){
 mig_status[ST_STATE]=(U32)CURRENT.run.state;
 mig_status[ST_EPOCH]=CURRENT.roster.epoch;
 mig_status[ST_ELECTION]=CURRENT.plan.election;
 mig_status[ST_VOTERS]=CURRENT.plan.mask;
}
static void set_state(int state){CURRENT.run.state=state;sync_status();}
static int voter_in(const Migration*m,int slot){return m->plan.have&&(U32)slot<MIG_SLOTS&&(m->plan.mask>>slot&1);}
static int voter(int slot){return voter_in(&CURRENT,slot);}
static void clear_replacement(void){
 if(REPLACEMENT.roster.open)clear_bytes(&REPLACEMENT,sizeof(REPLACEMENT));
}
static void promote(void){
 current_index^=1u;
 clear_replacement();
 sync_status();
}
static void retire_current(void){
 if(REPLACEMENT.roster.open)promote();
 else{clear_bytes(&CURRENT,sizeof(CURRENT));sync_status();}
}
void mig_reset(void){
 clear_bytes(&pending,sizeof(pending));
 clear_bytes(&binding,sizeof(binding));
 clear_bytes(&old,sizeof(old));
 clear_bytes(sessions,sizeof(sessions));
 current_index=0;
 sync_status();
}
int mig_has_session(void){return binding.epoch||pending.open||old.on;}
int mig_state(void){return CURRENT.run.state;}
int mig_pending(void){return mig_state()==MIG_ELECTING;}
int mig_standing(void){return mig_pending()&&(CURRENT.run.vote>=0||CURRENT.run.offered>=0);}
int mig_excluded(void){return CURRENT.roster.open&&CURRENT.plan.have&&!voter(CURRENT.roster.self);}
U32 mig_replacement_epoch(void){return REPLACEMENT.roster.epoch;}
int mig_private_ip(U32 ip){
 return ip==0x7f000001u||ip>>24==10||ip>>20==0xac1||ip>>16==0xc0a8;
}

/* ---- sending ---- */
static void send_ums1_under(const Roster*r,int to,int op,int candidate,U32 serial,U32 mask,U32 total,U32 offset){
 U8 d[MIG_HEAD+MIG_TAG_BYTES];
 if(!r->open||(U32)to>=MIG_SLOTS||to==r->self||!r->slot[to].have||!r->slot[to].role||!r->slot[to].port)return;
 d[0]='U';d[1]='M';d[2]='S';d[3]='1';
 for(int i=0;i<8;++i)d[4+i]=r->session[i];
 d[12]=(U8)r->self;d[13]=(U8)to;d[14]=(U8)op;d[15]=(U8)candidate;
 wr32(d+16,serial);wr32(d+20,mask);wr32(d+24,total);wr32(d+28,offset);
 wr64(d+32,r->slot[r->self].xuid);wr64(d+40,(U32)candidate<MIG_SLOTS?r->slot[candidate].xuid:0);
 hmac16(r->key,16,d,MIG_HEAD,0,0,d+MIG_HEAD);
 mig_env_send(r->slot[to].ip,r->slot[to].port,d,sizeof(d));
}
static void send_umr1(const Roster*r,int to,int ack,U32 value){
 U8 d[19];
 if((U32)to>=MIG_SLOTS||to==r->self||!r->slot[to].have||!r->slot[to].role||!r->slot[to].port)return;
 d[0]='U';d[1]='M';d[2]='R';d[3]='1';
 for(int i=0;i<8;++i)d[4+i]=r->session[i];
 d[12]=(U8)r->self;d[13]=(U8)to;d[14]=(U8)ack;wr32(d+15,value);
 mig_env_send(r->slot[to].ip,r->slot[to].port,d,sizeof(d));
}
static void send_votes(const Roster*r,int vote,U32 election,U32 mask){
 for(int i=0;i<MIG_SLOTS;++i)if(r->mask>>i&1)send_ums1_under(r,i,MIG_OP_VOTE,vote,election,mask,0,0);
}

/* ---- the reliable commands ---- */
static int take_open(int argc,const char*const*w){
 U32 protocol,security,host,self,epoch;U64 mask;Roster r;
 if(argc!=9||!number(w[1],&protocol)||!number(w[2],&security)||!number(w[5],&host)||!number(w[6],&self)||!hex_number(w[7],1,8,&mask)||!number(w[8],&epoch))return MIG_FORM;
 clear_bytes(&r,sizeof(r));
 if(protocol!=2||!hex_bytes(w[3],r.session,8)||!hex_bytes(w[4],r.key,16))return MIG_FORM;
 if(security!=0||!mig_env_test_mode())return MIG_SECURITY;
 if(host>=MIG_SLOTS||self>=MIG_SLOTS||host==self||(mask>>MIG_SLOTS)||!(mask>>host&1)||!(mask>>self&1)||!epoch)return MIG_ROSTER;
 {int known=mig_env_self();if(known>=0&&known!=(int)self)return MIG_IDENTITY;}            /* the slot, where the game knows it; the XUID is checked when the roster closes */
 if(mig_pending()||mig_state()==MIG_ENDED)return MIG_STATE;
 if(mig_state()==MIG_DECIDED){
  /* Successors issue their own revision numbers. Require an actual reconnect
   * and the elected slot, identity and endpoint before resetting the floor. */
  if(!CURRENT.run.handed||(int)host!=CURRENT.run.ready)return MIG_SUCCESSOR;
 }else if(binding.epoch){
  if(epoch<=binding.epoch)return MIG_EPOCH;
  if((int)host!=binding.host||(int)self!=binding.self)return MIG_IDENTITY;
 }
 if((binding.epoch&&same(binding.session,r.session,8))||
    (CURRENT.roster.open&&same(CURRENT.roster.session,r.session,8))||
    (old.on&&same(old.roster.session,r.session,8)))return MIG_SESSION;
 r.host=(int)host;r.self=(int)self;r.mask=(U32)mask;r.epoch=epoch;r.open=1;
 pending=r;
 return MIG_OK;
}
static int take_entry(int argc,const char*const*w){
 U32 epoch,slot,family,role,ip,port;U64 xuid;
 if(!pending.open)return MIG_STATE;
 if(argc!=8||!number(w[1],&epoch)||!number(w[2],&slot)||!hex_number(w[3],16,16,&xuid)||!number(w[4],&family)||!number(w[5],&role)||!ipv4(w[6],&ip)||!number(w[7],&port)){pending.bad=1;return MIG_FORM;}
 if(epoch!=pending.epoch){pending.bad=1;return MIG_EPOCH;}
 /* role: 3 can take the match over and votes, 2 follows and votes, 0 does neither; 1 and every other bit are refused */
 if(slot>=MIG_SLOTS||!(pending.mask>>slot&1)||pending.slot[slot].have||!xuid||family>255||(role!=0&&role!=2&&role!=3)||!ip||!port||port>65535){pending.bad=1;return MIG_SLOT;}
 if((role&&(family!=1&&family!=2))||(role==3&&family!=1)){pending.bad=1;return MIG_SLOT;}
 /* A relayed seat may be public. Never send discovery or control to it. */
 if(role&&!mig_private_ip(ip)){pending.bad=1;return MIG_ADDRESS;}
 for(int i=0;i<MIG_SLOTS;++i)if(pending.slot[i].have&&pending.slot[i].xuid==xuid){pending.bad=1;return MIG_XUID;}
 pending.slot[slot].xuid=xuid;pending.slot[slot].ip=ip;pending.slot[slot].port=port;pending.slot[slot].family=(U8)family;pending.slot[slot].role=(U8)role;pending.slot[slot].have=1;
 ++pending.entries;
 return MIG_OK;
}
static int same_seat(const MigSlot*a,const MigSlot*b){
 return a->have&&b->have&&a->xuid==b->xuid&&a->ip==b->ip&&a->port==b->port;
}
static int held_fits(const Roster*fresh){
 const Roster*r=&CURRENT.roster;
 if(mig_state()!=MIG_STANDBY||!CURRENT.plan.committed||!voter(r->self))return 0;
 for(int i=0;i<MIG_SLOTS;++i){
  if(!voter(i)&&i!=r->host)continue;
  const MigSlot*a=&r->slot[i],*b=&fresh->slot[i];
  if(!same_seat(a,b)||a->role!=b->role||a->family!=b->family)return 0;
 }
 return 1;
}
static int install_roster(void){
 const MigSlot*host=&pending.slot[pending.host],*self=&pending.slot[pending.self];
 int known=mig_env_self(),successor=mig_state()==MIG_DECIDED;
 if((known>=0&&known!=pending.self)||!mig_env_is_me(self->xuid))return MIG_IDENTITY;
 if(mig_pending()||mig_state()==MIG_ENDED)return MIG_STATE;
 if(host->family!=1||host->role!=3||!mig_env_host(host->ip,host->port))return MIG_ADDRESS;
 if(self->role&&(self->role!=2||self->family!=2))return MIG_ROSTER;
 if(successor){
  if(!CURRENT.run.handed||CURRENT.run.ready!=pending.host||
     !same_seat(host,&CURRENT.roster.slot[CURRENT.run.ready]))return MIG_SUCCESSOR;
 }else if(binding.epoch){
  if(pending.epoch<=binding.epoch)return MIG_EPOCH;
  if(pending.host!=binding.host||pending.self!=binding.self||
     !same_seat(host,&binding.donor)||!same_seat(self,&binding.local))return MIG_IDENTITY;
 }
 if(successor&&CURRENT.run.vote>=0){
  old.roster=CURRENT.roster;old.election=CURRENT.plan.election;old.mask=CURRENT.plan.mask;
  old.vote=CURRENT.run.vote;old.until=CURRENT.run.since+MIG_ELECTION_MS;old.next=0;old.on=1;
 }
 binding.epoch=pending.epoch;binding.host=pending.host;binding.self=pending.self;
 binding.donor=*host;binding.local=*self;
 for(int i=0;i<8;++i)binding.session[i]=pending.session[i];
 clear_replacement();
 if(!self->role){
  /* Demotion is authoritative only after a complete validated batch. */
  retire_current();clear_bytes(&old,sizeof(old));return MIG_ROSTER;
 }
 Migration*m=held_fits(&pending)?&REPLACEMENT:&CURRENT;
 clear_bytes(m,sizeof(*m));
 m->roster=pending;
 m->run.state=MIG_STANDBY;
 m->run.offered=m->run.vote=m->run.ready=-1;
 for(int i=0;i<MIG_SLOTS;++i)m->peers[i].vote=-1;
 sync_status();
 return MIG_OK;
}
static int take_close(int argc,const char*const*w){
 U32 epoch,count;int why;
 if(!pending.open)return MIG_STATE;
 if(argc!=3||!number(w[1],&epoch)||!number(w[2],&count))why=MIG_FORM;
 else if(epoch!=pending.epoch)why=MIG_EPOCH;
 else if(pending.bad||count!=pending.entries||(int)count!=bits(pending.mask))why=MIG_COUNT;
 else why=install_roster();
 clear_bytes(&pending,sizeof(pending));
 return why;
}
static Migration*by_epoch(U32 epoch){
 if(CURRENT.roster.open&&epoch==CURRENT.roster.epoch)return &CURRENT;
 if(REPLACEMENT.roster.open&&epoch==REPLACEMENT.roster.epoch)return &REPLACEMENT;
 return 0;
}
static int take_token(int argc,const char*const*w){
 U32 epoch,slot;U8 t[16];
 if(argc!=4||!number(w[1],&epoch)||!number(w[2],&slot)||!hex_bytes(w[3],t,16))return MIG_FORM;
 Migration*m=by_epoch(epoch);
 if(!m)return MIG_EPOCH;
 if((int)slot!=m->roster.self)return MIG_SLOT;
 if(m->have_token&&!same(m->token,t,16))return MIG_CONFLICT;
 for(int i=0;i<16;++i)m->token[i]=t[i];
 m->have_token=1;
 return MIG_OK;
}
static int take_plan(int argc,const char*const*w){
 U32 epoch,election,count,slot,seen=0;U64 mask;U8 order[MIG_SLOTS];char text[48],*p=text;
 if(argc<5||!number(w[1],&epoch)||!number(w[2],&election)||!number(w[4],&count))return MIG_FORM;
 for(int i=5;i<argc;++i)if(!number(w[i],&slot))return MIG_FORM;
 Migration*m=by_epoch(epoch);
 if(!m||!m->have_token)return MIG_ROSTER;
 if(!election)return MIG_EPOCH;
 if(!hex_number(w[3],8,8,&mask))return MIG_MASK;
 if(count!=(U32)(argc-5))return MIG_COUNT;
 if(!count)return MIG_EMPTY;                                        /* an empty list cannot arm migration */
 for(int i=5;i<argc;++i){
  number(w[i],&slot);
  if(slot>=MIG_SLOTS||!(mask>>slot&1)||(seen>>slot&1))return MIG_SLOT;
  seen|=1u<<slot;order[i-5]=(U8)slot;
 }
 /* a voter must be a participant that votes, never the host; a candidate must be able to take the match over */
 if((U32)mask&~m->roster.mask||((U32)mask>>m->roster.host&1))return MIG_MASK;
 for(int i=0;i<MIG_SLOTS;++i)if(((U32)mask>>i&1)&&!(m->roster.slot[i].role&2))return MIG_MASK;
 for(U32 i=0;i<count;++i)if(m->roster.slot[order[i]].role!=3)return MIG_SLOT;
 if(m->plan.have){
  int equal=m->plan.election==election&&m->plan.mask==(U32)mask&&m->plan.count==count;
  for(U32 i=0;equal&&i<count;++i)equal=m->plan.order[i]==order[i];
  /* one plan per roster: the same one again is answered again, anything else under this roster is refused */
  if(!equal)return MIG_CONFLICT;
 }else{
  m->plan.have=1;m->plan.committed=0;m->plan.election=election;m->plan.mask=(U32)mask;m->plan.count=count;
  for(U32 i=0;i<count;++i)m->plan.order[i]=order[i];
  sync_status();
 }
 if(voter_in(m,m->roster.self)){
  p=put(p,"uncmigfa ");p=put_number(p,epoch);*p++=' ';p=put_number(p,election);*p=0;
  mig_env_reliable(text);
 }
 return MIG_OK;
}
static int take_commit(int argc,const char*const*w){
 U32 epoch,election;
 if(argc!=3||!number(w[1],&epoch)||!number(w[2],&election))return MIG_FORM;
 Migration*m=by_epoch(epoch);
 if(!m||!m->have_token)return MIG_ROSTER;
 if(!m->plan.have||election!=m->plan.election)return MIG_EPOCH;
 m->plan.committed=1;
 if(m==&REPLACEMENT)promote();
 return MIG_OK;
}
/* w[0] is the word after the T. 0 when taken. A command this file does not know returns MIG_UNKNOWN. */
int mig_command(int argc,const char*const*w,U32 now){
 int why=MIG_UNKNOWN;
 (void)now;
 if(argc<1||!w||!w[0])return MIG_FORM;
 for(int i=1;i<argc;++i)if(!w[i])return MIG_FORM;
 if(word_is(w[0],"uncmig"))why=take_open(argc,w);
 else if(word_is(w[0],"uncmigs"))why=take_entry(argc,w);
 else if(word_is(w[0],"uncmige"))why=take_close(argc,w);
 else if(word_is(w[0],"uncmigt"))why=take_token(argc,w);
 else if(word_is(w[0],"uncmigf"))why=take_plan(argc,w);
 else if(word_is(w[0],"uncmigfc"))why=take_commit(argc,w);
 return why?refused(why,100):MIG_OK;
}

/* ---- datagrams ---- */
static int certified(int candidate){
 int votes=0;
 if(!CURRENT.plan.have||!voter(candidate))return 0;
 for(int i=0;i<MIG_SLOTS;++i){
  if(!voter(i))continue;
  if(i==CURRENT.roster.self?CURRENT.run.vote==candidate:CURRENT.peers[i].vote==candidate)++votes;
 }
 return votes*2>bits(CURRENT.plan.mask);
}
static void open_election(U32 now){
 if(CURRENT.run.state!=MIG_STANDBY)return;
 clear_replacement();
 clear_bytes(&pending,sizeof(pending));
 set_state(MIG_ELECTING);CURRENT.run.since=now?now:1;CURRENT.run.claim_at=0;
}
static void end_election(void){set_state(MIG_ENDED);}
/* the earlier of 45 s from the election's opening and 10 s from the first Claim */
static int expired(U32 now){return CURRENT.run.state==MIG_ELECTING&&(now-CURRENT.run.since>=MIG_ELECTION_MS||(CURRENT.run.claim_at&&now-CURRENT.run.claim_at>=MIG_CLAIM_MS));}
/* The checks every UMS1 datagram meets, in the order the vectors' reader applies them; then the ones this player adds. */
static int ums1_verdict(const Migration*m,U32 ip,U32 port,const U8*d,int n){
 int sender,recipient,op;U32 serial,total,offset,payload;U8 tag[16];
 if(n<MIG_HEAD+MIG_TAG_BYTES||n>MIG_HEAD+MIG_CHUNK+MIG_TAG_BYTES)return MIG_FORM;
 if(!m->roster.open)return MIG_STATE;
 if(!same(d+4,m->roster.session,8))return MIG_SESSION;
 sender=d[12];recipient=d[13];op=d[14];payload=(U32)n-MIG_HEAD-MIG_TAG_BYTES;
 if(sender>=MIG_SLOTS||recipient>=MIG_SLOTS||!m->roster.slot[sender].have||!m->roster.slot[recipient].have||op>MIG_OP_CLAIM||(payload!=0)!=(op==MIG_OP_CHUNK))return MIG_FORM;
 if(m->roster.slot[sender].ip!=ip||m->roster.slot[sender].port!=port)return MIG_ADDRESS;
 hmac16(m->roster.key,16,d,(U32)n-MIG_TAG_BYTES,0,0,tag);
 if(!same(tag,d+n-MIG_TAG_BYTES,MIG_TAG_BYTES))return MIG_TAG;
 if(rd64(d+32)!=m->roster.slot[sender].xuid)return MIG_XUID;
 serial=rd32(d+16);total=rd32(d+24);offset=rd32(d+28);
 if(op==MIG_OP_VOTE&&!voter_in(m,sender))return MIG_ELECTORATE;
 if(!m->roster.slot[sender].role)return MIG_SENDER;
 if((op==MIG_OP_RETIRE||op==MIG_OP_REACH)&&serial!=m->roster.epoch)return MIG_EPOCH;
 if(op==MIG_OP_CHUNK&&(offset%MIG_CHUNK||offset>=total||payload!=(total-offset>MIG_CHUNK?(U32)MIG_CHUNK:total-offset)))return MIG_FORM;
 if(recipient!=m->roster.self||sender==m->roster.self)return MIG_NOT_OURS;
 return MIG_OK;
}
/* Offer, Vote, Claim and Ready against the committed plan */
static int election_verdict(const U8*d){
 int sender=d[12],op=d[14],candidate=d[15];
 if(!CURRENT.plan.have||!CURRENT.plan.committed)return MIG_STATE;
 if(candidate!=CURRENT.plan.order[0]||rd64(d+40)!=CURRENT.roster.slot[CURRENT.plan.order[0]].xuid)return MIG_CANDIDATE;
 if(rd32(d+16)!=CURRENT.plan.election)return MIG_ELECTION_EPOCH;             /* an Offer too, since revision 4 */
 if(rd32(d+20)!=CURRENT.plan.mask)return MIG_MASK;
 if(rd32(d+24)>(op==MIG_OP_OFFER?1u:0u))return MIG_ROUND;             /* an Offer's total: 0 the host leaves, 1 it stays as a player; otherwise round 0 */
 if(rd32(d+28))return MIG_OFFSET;
 if(op==MIG_OP_OFFER&&sender!=CURRENT.roster.host)return MIG_SENDER;         /* only the donor offers */
 if((op==MIG_OP_READY||op==MIG_OP_CLAIM)&&sender!=candidate)return MIG_SENDER;
 return MIG_OK;
}
static int take_ums1(Migration*m,U32 ip,U32 port,const U8*d,int n,U32 now){
 int why=ums1_verdict(m,ip,port,d,n),sender,op,from_host;Peer*p;
 if(why)return why;
 sender=d[12];op=d[14];from_host=sender==m->roster.host;p=&m->peers[sender];
 if(m==&CURRENT&&expired(now)){end_election();return MIG_STATE;}
 p->seen=now?now:1;
 switch(op){
 case MIG_OP_HELLO:
  if(rd32(d+28))send_ums1_under(&m->roster,sender,MIG_OP_ECHO,255,0,0,0,rd32(d+28));
  if(from_host){
   /* the host is heard: no election opens on its silence, and one that has not voted yet and was not offered is called off */
   if(m==&CURRENT&&CURRENT.run.state==MIG_ELECTING&&CURRENT.run.vote<0&&CURRENT.run.offered<0){set_state(MIG_STANDBY);CURRENT.run.since=0;}
   if(m->run.state==MIG_STANDBY)m->run.last_host=now?now:1;
  }
  return MIG_OK;
 case MIG_OP_ECHO:
  if(rd32(d+28)&&rd32(d+28)==p->ping_token&&now-p->ping_at<=MIG_SEEN_MS){p->rtt=now-p->ping_at?now-p->ping_at:1;p->ping_token=0;}
  return MIG_OK;
 case MIG_OP_RETIRE:
  /* the host withdraws the roster (a player joined or left): nothing stands unless a vote or an offer already does */
  if(!from_host)return MIG_SENDER;
  if(m==&REPLACEMENT){clear_replacement();return MIG_OK;}
  if(mig_standing()||mig_state()==MIG_DECIDED||mig_state()==MIG_ENDED)return MIG_STATE;
  retire_current();
  return MIG_OK;
 case MIG_OP_CHUNK:case MIG_OP_ACK:case MIG_OP_REACH:
  return MIG_NOT_OURS;                                              /* a checkpoint, its acknowledgement, a reach report: for a candidate or the host */
 }
 /* The replacement becomes current on commit. Until then it can discover
  * and acknowledge its own plan, never initiate an election or provide votes. */
 if(m!=&CURRENT)return MIG_STATE;
 why=election_verdict(d);
 if(why)return why;
 if(!voter(CURRENT.roster.self))return MIG_ELECTORATE;
 if(op==MIG_OP_OFFER){
  if(CURRENT.run.state!=MIG_STANDBY&&CURRENT.run.state!=MIG_ELECTING)return MIG_STATE;
  if(CURRENT.run.vote<0){CURRENT.run.offered=d[15];CURRENT.run.planned=(int)rd32(d+24);if(CURRENT.run.state==MIG_STANDBY)open_election(now);}
  return MIG_OK;
 }
 if(op==MIG_OP_VOTE){
  if(p->vote<0)p->vote=d[15];                                       /* one vote for an election epoch */
  return MIG_OK;
 }
 if(CURRENT.run.state!=MIG_ELECTING)return MIG_STATE;                       /* over, or never begun here: a late Claim or Ready revives nothing */
 if(op==MIG_OP_CLAIM){
  if(CURRENT.run.vote!=d[15])return MIG_STATE;
  if(!CURRENT.run.claim_at)CURRENT.run.claim_at=now?now:1;                           /* ten seconds from the first one; another does not extend it */
  return MIG_OK;
 }
 /* Ready */
 if(CURRENT.run.vote!=d[15]||!certified(d[15]))return MIG_CANDIDATE;         /* not the candidate this player has seen a majority for */
 CURRENT.run.ready=d[15];CURRENT.run.ready_at=now?now:1;CURRENT.run.handed=0;set_state(MIG_DECIDED);
 return MIG_OK;
}
static int take_umr1(Migration*m,U32 ip,U32 port,const U8*d,int n,U32 now){
 int from,to;U32 value;Peer*p;
 if(n!=19||d[12]>=MIG_SLOTS||d[13]>=MIG_SLOTS||d[14]>1)return MIG_FORM;
 if(!m->roster.open)return MIG_STATE;
 from=d[12];to=d[13];
 if(to!=m->roster.self||from==m->roster.self)return MIG_NOT_OURS;
 if(!same(d+4,m->roster.session,8))return MIG_SESSION;
 if(!m->roster.slot[from].role||!m->roster.slot[from].have||m->roster.slot[from].ip!=ip||m->roster.slot[from].port!=port)return MIG_ADDRESS;
 value=rd32(d+15);p=&m->peers[from];
 if(!value)return MIG_FORM;
 if(!d[14]){
  if(!p->replied||now-p->replied>=MIG_PROBE_REPLY_MS){p->replied=now?now:1;send_umr1(&m->roster,from,1,value);}
 }else if(value==p->probe_token&&now-p->probe_sent<=5000){
  p->probe_token=0;p->heard=now?now:1;
 }
 return MIG_OK;
}
/* A datagram from the match's socket. 1 when it was one of this protocol's (taken or refused), 0 when it is someone else's. */
int mig_receive(U32 ip,U32 port,const U8*d,int n,U32 now){
 int why,kind;
 if(!d||n<4||d[0]!='U'||d[1]!='M'||(d[2]!='S'&&d[2]!='R')||d[3]!='1')return 0;
 Migration*m=n>=12&&REPLACEMENT.roster.open&&same(d+4,REPLACEMENT.roster.session,8)?&REPLACEMENT:&CURRENT;
 if(d[2]=='S'){why=take_ums1(m,ip,port,d,n,now);kind=n>14?d[14]:99;}
 else{why=take_umr1(m,ip,port,d,n,now);kind=50;}
 if(why){refused(why,kind);++mig_status[ST_REFUSED];}else ++mig_status[ST_TAKEN];
 return 1;
}
/* the verdict of the last datagram or command that was refused (the test reads it) */
int mig_last(void){return (int)mig_status[ST_LAST];}

/* Both rosters send independently. The Windows donor measures its own receive times:
 * the first authenticated packet for the replacement, then held traffic
 * >=700 ms later and <=1500 ms old. Do not try to infer delivery here. */
static void control_frame(Migration*m,U32 now){
 const Roster*r=&m->roster;
 Election*e=&m->run;
 if(!r->open||e->state==MIG_ENDED)return;
 if(!e->next_control||(int)(now-e->next_control)>=0){
  e->next_control=now+MIG_HELLO_MS;
  for(int i=0;i<MIG_SLOTS;++i){
   Peer*p=&m->peers[i];
   if(!r->slot[i].role||i==r->self)continue;
   p->ping_token=now;p->ping_at=now;
   send_ums1_under(r,i,MIG_OP_HELLO,255,0,m->plan.have?m->plan.mask:0,0,p->ping_token);
   if(e->state==MIG_STANDBY&&(!p->probe_at||now-p->probe_at>=MIG_PROBE_MS)){
    p->probe_at=now;if(!++e->sequence)++e->sequence;
    p->probe_token=e->sequence;p->probe_sent=now;send_umr1(r,i,0,p->probe_token);
   }
  }
  if((e->state==MIG_ELECTING||e->state==MIG_DECIDED)&&e->vote>=0)
   send_votes(r,e->vote,m->plan.election,m->plan.mask);
 }
 if(e->state==MIG_STANDBY&&(!e->next_reach||(int)(now-e->next_reach)>=0)){
  U32 heard=0;
  e->next_reach=now+MIG_REACH_MS;
  for(int i=0;i<MIG_SLOTS;++i)if(m->peers[i].heard&&now-m->peers[i].heard<=MIG_HEARD_MS)heard|=1u<<i;
  send_ums1_under(r,r->host,MIG_OP_REACH,255,r->epoch,heard,0,0);
 }
}
void mig_frame(U32 now,int game_traffic){
 Election*e=&CURRENT.run;
 if(!now)now=1;
 if(old.on){
  if((int)(now-old.until)>=0)clear_bytes(&old,sizeof(old));
  else if(!old.next||(int)(now-old.next)>=0){
   old.next=now+MIG_HELLO_MS;
   send_votes(&old.roster,old.vote,old.election,old.mask);
  }
 }
 if(!CURRENT.roster.open)return;
 if(e->state==MIG_STANDBY&&CURRENT.plan.committed&&voter(CURRENT.roster.self)&&
    !game_traffic&&e->last_host&&now-e->last_host>MIG_SEEN_MS&&mig_env_crash_test())
  open_election(now);
 if(e->state==MIG_ELECTING){
  if(e->vote<0&&e->offered<0&&game_traffic){set_state(MIG_STANDBY);e->since=0;}
  else if(expired(now))end_election();
  else if(e->vote<0&&CURRENT.plan.committed&&voter(CURRENT.roster.self)&&
          (e->offered>=0||now-e->since>=MIG_VOTE_AFTER_MS)){
   e->vote=CURRENT.plan.order[0];e->next_control=now;
  }
 }
 if(e->state==MIG_DECIDED&&now-e->since>=MIG_ELECTION_MS)e->vote=-1;
 control_frame(&CURRENT,now);
 if(REPLACEMENT.roster.open)control_frame(&REPLACEMENT,now);
}
/* Once for an election that ended with a new host: where to reconnect. The caller runs the game's own migration to it. */
int mig_decision(MigDecision*out){
 if(CURRENT.run.state!=MIG_DECIDED||CURRENT.run.handed||CURRENT.run.ready<0)return 0;
 CURRENT.run.handed=1;
 out->slot=CURRENT.run.ready;out->ip=CURRENT.roster.slot[CURRENT.run.ready].ip;out->port=CURRENT.roster.slot[CURRENT.run.ready].port;out->xuid=CURRENT.roster.slot[CURRENT.run.ready].xuid;
 for(int i=0;i<8;++i)out->session[i]=CURRENT.roster.session[i];
 return 1;
}
int mig_proof_target(U32 ip,U32 port){
 if(mig_state()!=MIG_DECIDED||!CURRENT.run.handed||CURRENT.run.ready<0)return 0;
 const MigSlot*s=&CURRENT.roster.slot[CURRENT.run.ready];
 return s->ip==ip&&s->port==port;
}
/* The 32 hex digits for userinfo's uncMigToken, for the challenge the new host just gave. 0 when there is nothing to prove with. */
int mig_proof(U32 challenge,U32 now,char*out){
 U8 m[40],mac[16];static const char digits[]="0123456789abcdef";
 if(CURRENT.run.state!=MIG_DECIDED||CURRENT.run.ready<0||!CURRENT.have_token||now-CURRENT.run.ready_at>MIG_PROOF_MS)return 0;
 m[0]='u';m[1]='n';m[2]='c';m[3]='m';m[4]='i';m[5]='g';m[6]='1';
 for(int i=0;i<8;++i)m[7+i]=CURRENT.roster.session[i];
 wr32(m+15,CURRENT.roster.epoch);m[19]=(U8)CURRENT.roster.self;wr64(m+20,CURRENT.roster.slot[CURRENT.roster.self].xuid);wr32(m+28,challenge);wr64(m+32,CURRENT.roster.slot[CURRENT.run.ready].xuid);
 hmac16(CURRENT.token,16,m,40,0,0,mac);
 for(int i=0;i<16;++i){out[2*i]=digits[mac[i]>>4];out[2*i+1]=digits[mac[i]&15];}
 out[32]=0;
 return 1;
}
