/* F127: host migration, the follower (step W1 of HANDOFF_WIIU_TO_ERIK_HOST_MIGRATION_LAYOUT_20261129.md, sections 9 to 11).

   A match that a Windows player hosts can move to another Windows player when the host leaves. A Wii U player cannot
   take the match over (the checkpoint is the Windows game's own save), but it takes part in choosing the new host and
   follows the result. This file is that part and nothing else: it never restores a checkpoint and never hosts.

   It is the protocol only. It reads and writes bytes and text, keeps the state, and tells its caller what to do; the
   game's side (the socket, the reliable command, the reconnect) is unc_migrate_game.c. The host test runs this file
   against UNC_MIGRATION_VECTORS_20261129/vectors.json, revision 3, the file both lanes produce and consume.

   What comes in
   - reliable server commands from the host (the game's own connection), words after the T:
       uncmig  2 <security 0> <session, 16 hex> <key, 32 hex> <host slot> <recipient slot> <participant mask, hex> <epoch>
       uncmigs <epoch> <slot> <xuid, 16 hex> <family> <role> <ipv4> <port>      one for each participant
       uncmige <epoch> <count>                                                   the roster is installed here, whole or not at all
       uncmigt <epoch> <slot> <token, 32 hex>                                    this player's reconnect secret
       uncmigf <roster epoch> <election epoch> <voter mask, 8 hex> <count> <slots, best first>     the plan
       uncmigfc <roster epoch> <election epoch>                                  the plan is committed: a vote may follow
     Security 0 is a plaintext key and is taken only when the test mode is explicitly on (mig_env_test_mode).
   - datagrams from the other participants, on the socket the match already uses:
       UMS1  48-byte header, little-endian fields, a payload for Chunk only, then HMAC-SHA256(key, all before)[0..15]
       UMR1  19 bytes, a reachability probe and its answer
   What goes out
   - the reliable client command  uncmigfa <roster epoch> <election epoch>  when a plan names this player a voter
   - Hello to every participant every 500 ms, Echo for a Hello's token, Reach to the host every second (whom this
     player has heard by probe within 30 s), a probe to every participant every 10 s, and, in an election, its one Vote
   The election, as the two lanes froze it (revision 3)
   - a plan is one for a host's tenure; a second, different plan under the same epochs is refused
   - a vote needs the committed plan and this player's bit in its voter mask, and is for the plan's first entry only;
     it is cast once for an election epoch and never changed
   - an election opens on the host's Offer of that entry, or, only with the crash-test switch on, 1.4 s after the host
     has been silent for 5.5 s with no game packet
   - a Claim (operation 9) from that candidate starts a ten-second wait for its Ready; a second Claim does not extend it
   - a Ready counts only from the candidate this player has itself seen a strict majority of the voters vote for
   - no Ready in time, or 45 s of election: over. The player is left to the game's own "host disconnected".
   A player whose bit is clear in the voter mask does nothing here and leaves with that notice when the host goes.

   The reconnect proof (mig_proof): userinfo key uncMigToken = 32 hex digits of the first 16 bytes of
   HMAC-SHA256(token, "uncmig1" + session + epoch u32 LE + slot + xuid u64 LE + challenge u32 LE + successor xuid u64 LE). */
#include "unc_migrate.h"

enum{MIG_SLOTS=18,MIG_HELLO_MS=500,MIG_SEEN_MS=5500,MIG_VOTE_AFTER_MS=1400,MIG_ELECTION_MS=45000,MIG_CLAIM_MS=10000,
     MIG_PROBE_MS=10000,MIG_PROBE_REPLY_MS=1000,MIG_HEARD_MS=30000,MIG_REACH_MS=1000,MIG_PROOF_MS=60000,MIG_HEAD=48,MIG_TAG_BYTES=16,MIG_CHUNK=1024};
enum{MIG_OP_HELLO,MIG_OP_CHUNK,MIG_OP_ACK,MIG_OP_OFFER,MIG_OP_VOTE,MIG_OP_READY,MIG_OP_ECHO,MIG_OP_RETIRE,MIG_OP_REACH,MIG_OP_CLAIM};
typedef struct{U64 xuid;U32 ip,port;U8 family,role,have;}MigSlot;

/* ---- SHA-256 and HMAC (FIPS 180-4, RFC 2104); the test checks them against the vectors' tags ---- */
typedef struct{U32 h[8],used,total;U8 block[64];}Sha;
static const U32 sha_k[64]={
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static U32 ror(U32 x,int n){return x>>n|x<<(32-n);}
static void sha_block(Sha*s,const U8*p){
 U32 w[64],v[8];
 for(int i=0;i<16;++i)w[i]=(U32)p[4*i]<<24|(U32)p[4*i+1]<<16|(U32)p[4*i+2]<<8|p[4*i+3];
 for(int i=16;i<64;++i)w[i]=w[i-16]+(ror(w[i-15],7)^ror(w[i-15],18)^w[i-15]>>3)+w[i-7]+(ror(w[i-2],17)^ror(w[i-2],19)^w[i-2]>>10);
 for(int i=0;i<8;++i)v[i]=s->h[i];
 for(int i=0;i<64;++i){
  U32 a=v[0],e=v[4];
  U32 t1=v[7]+(ror(e,6)^ror(e,11)^ror(e,25))+((e&v[5])^(~e&v[6]))+sha_k[i]+w[i];
  U32 t2=(ror(a,2)^ror(a,13)^ror(a,22))+((a&v[1])^(a&v[2])^(v[1]&v[2]));
  for(int j=7;j>0;--j)v[j]=v[j-1];
  v[4]+=t1;v[0]=t1+t2;
 }
 for(int i=0;i<8;++i)s->h[i]+=v[i];
}
static void sha_init(Sha*s){
 static const U32 start[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 for(int i=0;i<8;++i)s->h[i]=start[i];
 s->used=s->total=0;
}
static void sha_add(Sha*s,const U8*p,U32 n){
 s->total+=n;
 for(U32 i=0;i<n;++i){s->block[s->used++]=p[i];if(s->used==64){sha_block(s,s->block);s->used=0;}}
}
static void sha_end(Sha*s,U8*out){
 U32 bits_hi=s->total>>29,bits_lo=s->total<<3;U8 one=0x80,zero=0,length[8];
 sha_add(s,&one,1);while(s->used!=56)sha_add(s,&zero,1);
 for(int i=0;i<4;++i){length[i]=(U8)(bits_hi>>(24-8*i));length[4+i]=(U8)(bits_lo>>(24-8*i));}
 sha_add(s,length,8);
 for(int i=0;i<8;++i)for(int j=0;j<4;++j)out[4*i+j]=(U8)(s->h[i]>>(24-8*j));
}
/* HMAC-SHA256 over two pieces, cut to its first 16 bytes. The key is at most 64 bytes here (16), so it is only padded. */
static void hmac16(const U8*key,U32 key_bytes,const U8*a,U32 an,const U8*b,U32 bn,U8*out){
 Sha s;U8 pad[64],inner[32],full[32];
 for(U32 i=0;i<64;++i)pad[i]=(U8)((i<key_bytes?key[i]:0)^0x36);
 sha_init(&s);sha_add(&s,pad,64);sha_add(&s,a,an);if(bn)sha_add(&s,b,bn);sha_end(&s,inner);
 for(U32 i=0;i<64;++i)pad[i]=(U8)((i<key_bytes?key[i]:0)^0x5c);
 sha_init(&s);sha_add(&s,pad,64);sha_add(&s,inner,32);sha_end(&s,full);
 for(int i=0;i<16;++i)out[i]=full[i];
}

/* ---- bytes and text ---- */
static U32 rd32(const U8*p){return (U32)p[0]|(U32)p[1]<<8|(U32)p[2]<<16|(U32)p[3]<<24;}
static U64 rd64(const U8*p){return (U64)rd32(p)|(U64)rd32(p+4)<<32;}
static void wr32(U8*p,U32 v){p[0]=(U8)v;p[1]=(U8)(v>>8);p[2]=(U8)(v>>16);p[3]=(U8)(v>>24);}
static void wr64(U8*p,U64 v){wr32(p,(U32)v);wr32(p+4,(U32)(v>>32));}
static int same(const U8*a,const U8*b,U32 n){U32 d=0;for(U32 i=0;i<n;++i)d|=(U32)(a[i]^b[i]);return !d;}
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
typedef struct{U32 epoch,mask,entries,bad;int host,self,open;U8 session[8],key[16];MigSlot slot[MIG_SLOTS];}Roster;
typedef struct{U32 seen,probe_at,probe_token,probe_sent,heard,replied,ping_token,ping_at,rtt;int vote;}Peer;
static Roster pending,roster;                 /* pending: being received; roster: installed (roster.open is 1 then) */
static U8 token[16];static int have_token;
static struct{U32 election,mask,count;U8 order[MIG_SLOTS];int have,committed;}plan;
static Peer others[MIG_SLOTS];
static struct{U32 last_host,since,claim_at,ready_at,next_control,next_reach,sequence;int state,offered,vote,ready,handed,planned;}run;
/* the vote of an election that ended with a new host, repeated to that election's own deadline under the old roster, apart from
   whatever the new host has installed since (slower followers may still be counting) */
static struct{Roster roster;U32 election,mask,until,next;int vote,on;}old;
/* for the support log and the test: the state, the last refusal and what it was, counts of datagrams taken and refused */
volatile U32 mig_status[8];
enum{ST_STATE=MIG_ST_STATE,ST_LAST=MIG_ST_LAST,ST_LAST_KIND=MIG_ST_LAST_KIND,ST_TAKEN=MIG_ST_TAKEN,ST_REFUSED=MIG_ST_REFUSED,ST_EPOCH=MIG_ST_EPOCH,ST_ELECTION=MIG_ST_ELECTION,ST_VOTERS=MIG_ST_VOTERS};

static void clear_bytes(void*p,U32 n){U8*b=p;for(U32 i=0;i<n;++i)b[i]=0;}
static int refused(int why,int kind){mig_status[ST_LAST]=(U32)why;mig_status[ST_LAST_KIND]=(U32)kind;return why;}
static void set_state(int s){run.state=s;mig_status[ST_STATE]=(U32)s;}
static int voter(int slot){return plan.have&&(U32)slot<MIG_SLOTS&&(plan.mask>>slot&1);}
static void clear_run(void){
 clear_bytes(&run,sizeof(run));clear_bytes(others,sizeof(others));clear_bytes(&plan,sizeof(plan));
 run.offered=run.vote=run.ready=-1;
 for(int i=0;i<MIG_SLOTS;++i)others[i].vote=-1;
 mig_status[ST_ELECTION]=mig_status[ST_VOTERS]=0;
}
/* forget everything: the match is over, or this player left it */
void mig_reset(void){
 clear_bytes(&pending,sizeof(pending));clear_bytes(&roster,sizeof(roster));clear_bytes(token,sizeof(token));have_token=0;
 clear_run();set_state(MIG_IDLE);mig_status[ST_EPOCH]=0;old.on=0;
}
/* One plan for a host's tenure: once a plan was proposed, a change of the roster (a join, a leave) ends migration under this
   host. Nothing more is taken from it; the match goes on. A new host, or the end of the session, starts afresh. */
static void disarm(void){mig_reset();set_state(MIG_DISARMED);}
static int tenure_spent(void){return roster.open&&plan.have&&run.state!=MIG_DECIDED;}
int mig_state(void){return run.state;}
/* an election is running and has not ended: the caller holds the game's own connection timeout while this is 1 */
int mig_pending(void){return run.state==MIG_ELECTING;}
/* F130: an election is running and can no longer be called off (the host offered, or this player voted): it ends with a new host
   or by its limits. The caller shows the game's migration screen from here on, as the Windows build does while one is pending. */
int mig_standing(void){return run.state==MIG_ELECTING&&(run.vote>=0||run.offered>=0);}
/* the player is not one of the voters of an armed plan: it leaves with the game's notice when the host goes */
int mig_excluded(void){return roster.open&&plan.have&&!voter(roster.self);}

/* ---- sending ---- */
static void send_ums1_under(const Roster*r,int to,int op,int candidate,U32 serial,U32 mask,U32 total,U32 offset){
 U8 d[MIG_HEAD+MIG_TAG_BYTES];
 if(!r->open||(U32)to>=MIG_SLOTS||to==r->self||!r->slot[to].have||!r->slot[to].port)return;
 d[0]='U';d[1]='M';d[2]='S';d[3]='1';
 for(int i=0;i<8;++i)d[4+i]=r->session[i];
 d[12]=(U8)r->self;d[13]=(U8)to;d[14]=(U8)op;d[15]=(U8)candidate;
 wr32(d+16,serial);wr32(d+20,mask);wr32(d+24,total);wr32(d+28,offset);
 wr64(d+32,r->slot[r->self].xuid);wr64(d+40,(U32)candidate<MIG_SLOTS?r->slot[candidate].xuid:0);
 hmac16(r->key,16,d,MIG_HEAD,0,0,d+MIG_HEAD);
 mig_env_send(r->slot[to].ip,r->slot[to].port,d,sizeof(d));
}
static void send_ums1(int to,int op,int candidate,U32 serial,U32 mask,U32 total,U32 offset){send_ums1_under(&roster,to,op,candidate,serial,mask,total,offset);}
static void send_umr1(int to,int ack,U32 value){
 U8 d[19];
 if((U32)to>=MIG_SLOTS||to==roster.self||!roster.slot[to].have||!roster.slot[to].port)return;
 d[0]='U';d[1]='M';d[2]='R';d[3]='1';
 for(int i=0;i<8;++i)d[4+i]=roster.session[i];
 d[12]=(U8)roster.self;d[13]=(U8)to;d[14]=(U8)ack;wr32(d+15,value);
 mig_env_send(roster.slot[to].ip,roster.slot[to].port,d,sizeof(d));
}
static void send_vote(void){
 for(int i=0;i<MIG_SLOTS;++i)if(roster.mask>>i&1)send_ums1(i,MIG_OP_VOTE,run.vote,plan.election,plan.mask,0,0);
}

/* ---- the reliable commands ---- */
static int take_open(int argc,const char*const*w){
 U32 protocol,security,host,self,epoch;U64 mask;Roster r;
 if(argc!=9||!number(w[1],&protocol)||!number(w[2],&security)||!number(w[5],&host)||!number(w[6],&self)||!hex_number(w[7],1,8,&mask)||!number(w[8],&epoch))return MIG_FORM;
 clear_bytes(&r,sizeof(r));
 if(protocol!=2||!hex_bytes(w[3],r.session,8)||!hex_bytes(w[4],r.key,16))return MIG_FORM;
 if(security!=0||!mig_env_test_mode())return MIG_SECURITY;        /* 1 is reserved for the design that is safe outside a LAN */
 if(host>=MIG_SLOTS||self>=MIG_SLOTS||host==self||(mask>>MIG_SLOTS)||!(mask>>host&1)||!(mask>>self&1)||!epoch)return MIG_ROSTER;
 {int known=mig_env_self();if(known>=0&&known!=(int)self)return MIG_IDENTITY;}            /* the slot, where the game knows it; the XUID is checked when the roster closes */
 if(run.state==MIG_DISARMED)return MIG_STATE;                       /* this host's tenure had its plan; nothing more is taken from it */
 if(run.state==MIG_DECIDED&&(int)host!=run.ready)return MIG_SUCCESSOR;  /* after an election only the host it chose may bring a roster (its XUID is checked when the roster closes) */
 if(run.state==MIG_ELECTING&&run.vote>=0)return MIG_STATE;          /* a vote is cast: it stands until the election ends */
 if(roster.open&&epoch==roster.epoch)return MIG_EPOCH;              /* the installed roster again, or another under its number */
 if(tenure_spent()){disarm();return MIG_STATE;}                      /* a roster change after a plan was proposed */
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
 for(int i=0;i<MIG_SLOTS;++i)if(pending.slot[i].have&&pending.slot[i].xuid==xuid){pending.bad=1;return MIG_XUID;}
 pending.slot[slot].xuid=xuid;pending.slot[slot].ip=ip;pending.slot[slot].port=port;pending.slot[slot].family=(U8)family;pending.slot[slot].role=(U8)role;pending.slot[slot].have=1;
 ++pending.entries;
 return MIG_OK;
}
static int take_close(int argc,const char*const*w){
 U32 epoch,count;int why=MIG_OK,known=mig_env_self();
 if(!pending.open)return MIG_STATE;
 if(argc!=3||!number(w[1],&epoch)||!number(w[2],&count))why=MIG_FORM;
 else if(epoch!=pending.epoch)why=MIG_EPOCH;
 else if(pending.bad||count!=pending.entries||(int)count!=bits(pending.mask))why=MIG_COUNT;
 /* the roster must name this player in the slot it addresses: by its XUID always, and by the slot where the game knows it */
 else if((known>=0&&known!=pending.self)||!mig_env_is_me(pending.slot[pending.self].xuid))why=MIG_IDENTITY;
 else if(run.state==MIG_ELECTING&&run.vote>=0)why=MIG_STATE;
 else if(tenure_spent()){disarm();return MIG_STATE;}
 /* after an election: the host of the next tenure is the candidate this player followed, in its own seat, under the XUID it had
    in the roster the election was held in. Another player in that seat starts nothing. */
 else if(run.state==MIG_DECIDED&&(pending.host!=run.ready||pending.slot[pending.host].xuid!=roster.slot[run.ready].xuid))why=MIG_SUCCESSOR;
 else if(pending.slot[pending.self].role!=2){
  /* this build is a follower and nothing else. A whole roster that gives it another role (0: the host demoted it, or it never
     announced itself) takes it out: it stops its traffic under the old roster and plays on outside migration. */
  mig_reset();return MIG_ROSTER;
 }
 if(why){clear_bytes(&pending,sizeof(pending));return why;}          /* whole or not at all */
 if(run.state==MIG_DECIDED&&run.vote>=0){old.roster=roster;old.election=plan.election;old.mask=plan.mask;old.vote=run.vote;old.until=run.since+MIG_ELECTION_MS;old.next=0;old.on=1;}
 roster=pending;clear_bytes(&pending,sizeof(pending));
 clear_bytes(token,sizeof(token));have_token=0;clear_run();set_state(MIG_STANDBY);
 mig_status[ST_EPOCH]=roster.epoch;
 return MIG_OK;
}
static int take_token(int argc,const char*const*w){
 U32 epoch,slot;U8 t[16];
 if(argc!=4||!number(w[1],&epoch)||!number(w[2],&slot)||!hex_bytes(w[3],t,16))return MIG_FORM;
 if(!roster.open||epoch!=roster.epoch)return MIG_EPOCH;
 if((int)slot!=roster.self)return MIG_SLOT;
 for(int i=0;i<16;++i)token[i]=t[i];
 have_token=1;
 return MIG_OK;
}
static int take_plan(int argc,const char*const*w){
 U32 epoch,election,count,slot,seen=0;U64 mask;U8 order[MIG_SLOTS];char text[48],*p=text;
 if(argc<5||!number(w[1],&epoch)||!number(w[2],&election)||!number(w[4],&count))return MIG_FORM;
 for(int i=5;i<argc;++i)if(!number(w[i],&slot))return MIG_FORM;
 if(!roster.open||epoch!=roster.epoch)return MIG_ROSTER;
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
 if((U32)mask&~roster.mask||((U32)mask>>roster.host&1))return MIG_MASK;
 for(int i=0;i<MIG_SLOTS;++i)if(((U32)mask>>i&1)&&!(roster.slot[i].role&2))return MIG_MASK;
 for(U32 i=0;i<count;++i)if(roster.slot[order[i]].role!=3)return MIG_SLOT;
 if(plan.have){
  int equal=plan.election==election&&plan.mask==(U32)mask&&plan.count==count;
  for(U32 i=0;equal&&i<count;++i)equal=plan.order[i]==order[i];
  /* one plan for a host's tenure: the same one again is answered again, anything else under this roster is refused */
  if(!equal)return MIG_CONFLICT;
 }else{
  plan.have=1;plan.committed=0;plan.election=election;plan.mask=(U32)mask;plan.count=count;
  for(U32 i=0;i<count;++i)plan.order[i]=order[i];
  mig_status[ST_ELECTION]=election;mig_status[ST_VOTERS]=(U32)mask;
 }
 if(voter(roster.self)){
  p=put(p,"uncmigfa ");p=put_number(p,epoch);*p++=' ';p=put_number(p,election);*p=0;
  mig_env_reliable(text);
 }
 return MIG_OK;
}
static int take_commit(int argc,const char*const*w){
 U32 epoch,election;
 if(argc!=3||!number(w[1],&epoch)||!number(w[2],&election))return MIG_FORM;
 if(!roster.open||epoch!=roster.epoch)return MIG_ROSTER;
 if(!plan.have||election!=plan.election)return MIG_EPOCH;
 plan.committed=1;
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
 if(!plan.have||!voter(candidate))return 0;
 for(int i=0;i<MIG_SLOTS;++i){
  if(!voter(i))continue;
  if(i==roster.self?run.vote==candidate:others[i].vote==candidate)++votes;
 }
 return votes*2>bits(plan.mask);
}
static void open_election(U32 now){
 if(run.state!=MIG_STANDBY)return;
 set_state(MIG_ELECTING);run.since=now?now:1;run.claim_at=0;
}
static void end_election(void){set_state(MIG_ENDED);}
/* the earlier of 45 s from the election's opening and 10 s from the first Claim */
static int expired(U32 now){return run.state==MIG_ELECTING&&(now-run.since>=MIG_ELECTION_MS||(run.claim_at&&now-run.claim_at>MIG_CLAIM_MS));}
/* The checks every UMS1 datagram meets, in the order the vectors' reader applies them; then the ones this player adds. */
static int ums1_verdict(U32 ip,U32 port,const U8*d,int n){
 int sender,recipient,op;U32 serial,total,offset,payload;U8 tag[16];
 if(n<MIG_HEAD+MIG_TAG_BYTES||n>MIG_HEAD+MIG_CHUNK+MIG_TAG_BYTES)return MIG_FORM;
 if(!roster.open)return MIG_STATE;
 if(!same(d+4,roster.session,8))return MIG_SESSION;
 sender=d[12];recipient=d[13];op=d[14];payload=(U32)n-MIG_HEAD-MIG_TAG_BYTES;
 if(sender>=MIG_SLOTS||recipient>=MIG_SLOTS||!roster.slot[sender].have||!roster.slot[recipient].have||op>MIG_OP_CLAIM||(payload!=0)!=(op==MIG_OP_CHUNK))return MIG_FORM;
 if(roster.slot[sender].ip!=ip||roster.slot[sender].port!=port)return MIG_ADDRESS;
 hmac16(roster.key,16,d,(U32)n-MIG_TAG_BYTES,0,0,tag);
 if(!same(tag,d+n-MIG_TAG_BYTES,MIG_TAG_BYTES))return MIG_TAG;
 if(rd64(d+32)!=roster.slot[sender].xuid)return MIG_XUID;
 serial=rd32(d+16);total=rd32(d+24);offset=rd32(d+28);
 if(op==MIG_OP_VOTE&&!voter(sender))return MIG_ELECTORATE;
 if((op==MIG_OP_RETIRE||op==MIG_OP_REACH)&&serial!=roster.epoch)return MIG_EPOCH;
 if(op==MIG_OP_CHUNK&&(offset%MIG_CHUNK||offset>=total||payload!=(total-offset>MIG_CHUNK?(U32)MIG_CHUNK:total-offset)))return MIG_FORM;
 if(recipient!=roster.self||sender==roster.self)return MIG_NOT_OURS;
 return MIG_OK;
}
/* Offer, Vote, Claim and Ready against the committed plan */
static int election_verdict(const U8*d){
 int sender=d[12],op=d[14],candidate=d[15];
 if(!plan.have||!plan.committed)return MIG_STATE;
 if(candidate!=plan.order[0]||rd64(d+40)!=roster.slot[plan.order[0]].xuid)return MIG_CANDIDATE;
 if(rd32(d+16)!=plan.election)return MIG_ELECTION_EPOCH;             /* an Offer too, since revision 4 */
 if(rd32(d+20)!=plan.mask)return MIG_MASK;
 if(rd32(d+24)>(op==MIG_OP_OFFER?1u:0u))return MIG_ROUND;             /* an Offer's total: 0 the host leaves, 1 it stays as a player; otherwise round 0 */
 if(rd32(d+28))return MIG_OFFSET;
 if(op==MIG_OP_OFFER&&sender!=roster.host)return MIG_SENDER;         /* only the donor offers */
 if((op==MIG_OP_READY||op==MIG_OP_CLAIM)&&sender!=candidate)return MIG_SENDER;
 return MIG_OK;
}
static int take_ums1(U32 ip,U32 port,const U8*d,int n,U32 now){
 int why=ums1_verdict(ip,port,d,n),sender,op,from_host;Peer*p;
 if(why)return why;
 sender=d[12];op=d[14];from_host=sender==roster.host;p=&others[sender];
 p->seen=now?now:1;
 switch(op){
 case MIG_OP_HELLO:
  if(rd32(d+28))send_ums1(sender,MIG_OP_ECHO,255,0,0,0,rd32(d+28));
  if(from_host){
   /* the host is heard: no election opens on its silence, and one that has not voted yet and was not offered is called off */
   if(run.state==MIG_ELECTING&&run.vote<0&&run.offered<0){set_state(MIG_STANDBY);run.since=0;}
   if(run.state==MIG_STANDBY)run.last_host=now?now:1;
  }
  return MIG_OK;
 case MIG_OP_ECHO:
  if(rd32(d+28)&&rd32(d+28)==p->ping_token&&now-p->ping_at<=MIG_SEEN_MS){p->rtt=now-p->ping_at?now-p->ping_at:1;p->ping_token=0;}
  return MIG_OK;
 case MIG_OP_RETIRE:
  /* the host withdraws the roster (a player joined or left): nothing stands unless a vote or an offer already does */
  if(!from_host)return MIG_SENDER;
  if(run.vote>=0||run.offered>=0)return MIG_STATE;
  if(plan.have)disarm();else mig_reset();                           /* before a plan: discovery starts again; after one: this tenure's migration is over */
  return MIG_OK;
 case MIG_OP_CHUNK:case MIG_OP_ACK:case MIG_OP_REACH:
  return MIG_NOT_OURS;                                              /* a checkpoint, its acknowledgement, a reach report: for a candidate or the host */
 }
 why=election_verdict(d);
 if(why)return why;
 if(op==MIG_OP_OFFER){
  if(run.state!=MIG_STANDBY&&run.state!=MIG_ELECTING)return MIG_STATE;
  if(run.vote<0){run.offered=d[15];run.planned=(int)rd32(d+24);if(run.state==MIG_STANDBY)open_election(now);}
  return MIG_OK;
 }
 if(op==MIG_OP_VOTE){
  if(p->vote<0)p->vote=d[15];                                       /* one vote for an election epoch */
  return MIG_OK;
 }
 if(run.state!=MIG_ELECTING)return MIG_STATE;                       /* over, or never begun here: a late Claim or Ready revives nothing */
 if(expired(now)){end_election();return MIG_STATE;}                 /* judged here too: a late one fails even before the next frame */
 if(op==MIG_OP_CLAIM){
  if(!run.claim_at)run.claim_at=now?now:1;                           /* ten seconds from the first one; another does not extend it */
  return MIG_OK;
 }
 /* Ready */
 if(run.vote!=d[15]||!certified(d[15]))return MIG_CANDIDATE;         /* not the candidate this player has seen a majority for */
 run.ready=d[15];run.ready_at=now?now:1;run.handed=0;set_state(MIG_DECIDED);
 return MIG_OK;
}
static int take_umr1(U32 ip,U32 port,const U8*d,int n,U32 now){
 int from,to;U32 value;Peer*p;
 if(n!=19||d[12]>=MIG_SLOTS||d[13]>=MIG_SLOTS||d[14]>1)return MIG_FORM;
 if(!roster.open)return MIG_STATE;
 from=d[12];to=d[13];
 if(to!=roster.self||from==roster.self)return MIG_NOT_OURS;
 if(!same(d+4,roster.session,8))return MIG_SESSION;
 if(!roster.slot[from].have||roster.slot[from].ip!=ip||roster.slot[from].port!=port)return MIG_ADDRESS;
 value=rd32(d+15);p=&others[from];
 if(!value)return MIG_FORM;
 if(!d[14]){
  if(!p->replied||now-p->replied>=MIG_PROBE_REPLY_MS){p->replied=now?now:1;send_umr1(from,1,value);}
 }else if(value==p->probe_token&&now-p->probe_sent<=5000){
  p->probe_token=0;p->heard=now?now:1;
 }
 return MIG_OK;
}
/* A datagram from the match's socket. 1 when it was one of this protocol's (taken or refused), 0 when it is someone else's. */
int mig_receive(U32 ip,U32 port,const U8*d,int n,U32 now){
 int why,kind;
 if(n<4||d[0]!='U'||d[1]!='M'||(d[2]!='S'&&d[2]!='R')||d[3]!='1')return 0;
 if(d[2]=='S'){why=take_ums1(ip,port,d,n,now);kind=n>14?d[14]:99;}
 else{why=take_umr1(ip,port,d,n,now);kind=50;}
 if(why){refused(why,kind);++mig_status[ST_REFUSED];}else ++mig_status[ST_TAKEN];
 return 1;
}
/* the verdict of the last datagram or command that was refused (the test reads it) */
int mig_last(void){return (int)mig_status[ST_LAST];}

/* ---- the frame ---- */
/* now: milliseconds. game_traffic: a game packet came from the host within the last three seconds. */
void mig_frame(U32 now,int game_traffic){
 if(!now)now=1;
 /* the last election's vote, under the roster it was cast in, until that election's own 45 s are over */
 if(old.on){
  if((int)(now-old.until)>=0)old.on=0;
  else if((int)(now-old.next)>=0){
   old.next=now+MIG_HELLO_MS;
   for(int i=0;i<MIG_SLOTS;++i)if(old.roster.mask>>i&1)send_ums1_under(&old.roster,i,MIG_OP_VOTE,old.vote,old.election,old.mask,0,0);
  }
 }
 if(!roster.open||run.state==MIG_IDLE||run.state==MIG_DISARMED)return;
 /* the host has gone quiet (5.5 s without its Hello and 3 s without a game packet): an election opens only with the crash-test
    switch (a partition must not promote anyone) */
 if(run.state==MIG_STANDBY&&plan.have&&plan.committed&&voter(roster.self)&&mig_env_crash_test()&&!game_traffic&&run.last_host&&now-run.last_host>MIG_SEEN_MS)open_election(now);
 if(run.state==MIG_ELECTING){
  /* fresh traffic of the host before the vote calls the suspicion off (its Hello does the same in the packet handler) */
  if(run.vote<0&&run.offered<0&&game_traffic){set_state(MIG_STANDBY);run.since=0;}
  else if(expired(now))end_election();
  else if(run.vote<0&&plan.have&&plan.committed&&voter(roster.self)&&(run.offered>=0||now-run.since>=MIG_VOTE_AFTER_MS)){
   run.vote=plan.order[0];run.next_control=now;                      /* the one vote; it goes out below and every half second */
  }
 }
 if(run.state==MIG_DECIDED&&now-run.since>=MIG_ELECTION_MS)run.vote=-1;      /* the vote was repeated long enough for the others to count it */
 if((int)(now-run.next_control)>=0){
  run.next_control=now+MIG_HELLO_MS;
  for(int i=0;i<MIG_SLOTS;++i){
   Peer*p=&others[i];
   if(!(roster.mask>>i&1)||i==roster.self)continue;
   p->ping_token=now;p->ping_at=now;
   send_ums1(i,MIG_OP_HELLO,255,0,plan.have?plan.mask:0,0,p->ping_token);       /* serial 0 and score 0: it holds no checkpoint */
   if(!p->probe_at||now-p->probe_at>=MIG_PROBE_MS){
    p->probe_at=now;if(!++run.sequence)++run.sequence;
    p->probe_token=run.sequence;p->probe_sent=now;send_umr1(i,0,p->probe_token);
   }
  }
  if((run.state==MIG_ELECTING||run.state==MIG_DECIDED)&&run.vote>=0)send_vote();
 }
 if(run.state==MIG_STANDBY&&(int)(now-run.next_reach)>=0){
  U32 heard=0;
  run.next_reach=now+MIG_REACH_MS;
  for(int i=0;i<MIG_SLOTS;++i)if(others[i].heard&&now-others[i].heard<=MIG_HEARD_MS)heard|=1u<<i;
  send_ums1(roster.host,MIG_OP_REACH,255,roster.epoch,heard,0,0);
 }
}
/* Once for an election that ended with a new host: where to reconnect. The caller runs the game's own migration to it. */
int mig_decision(MigDecision*out){
 if(run.state!=MIG_DECIDED||run.handed||run.ready<0)return 0;
 run.handed=1;
 out->slot=run.ready;out->ip=roster.slot[run.ready].ip;out->port=roster.slot[run.ready].port;out->xuid=roster.slot[run.ready].xuid;
 for(int i=0;i<8;++i)out->session[i]=roster.session[i];
 return 1;
}
/* The 32 hex digits for userinfo's uncMigToken, for the challenge the new host just gave. 0 when there is nothing to prove with. */
int mig_proof(U32 challenge,U32 now,char*out){
 U8 m[40],mac[16];static const char digits[]="0123456789abcdef";
 if(run.state!=MIG_DECIDED||run.ready<0||!have_token||now-run.ready_at>MIG_PROOF_MS)return 0;
 m[0]='u';m[1]='n';m[2]='c';m[3]='m';m[4]='i';m[5]='g';m[6]='1';
 for(int i=0;i<8;++i)m[7+i]=roster.session[i];
 wr32(m+15,roster.epoch);m[19]=(U8)roster.self;wr64(m+20,roster.slot[roster.self].xuid);wr32(m+28,challenge);wr64(m+32,roster.slot[run.ready].xuid);
 hmac16(token,16,m,40,0,0,mac);
 for(int i=0;i<16;++i){out[2*i]=digits[mac[i]>>4];out[2*i+1]=digits[mac[i]&15];}
 out[32]=0;
 return 1;
}
