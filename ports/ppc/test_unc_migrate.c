/* Host test of unc_migrate.c (F148) against the vectors both lanes share. migrate_vectors.inc is vectors.json re-spelled
   as C tables by make_migrate_vectors.py; nothing in it was judged by Wii U code. The game's side is stand-ins here: a
   sent datagram and a reliable command are kept, the two switches and this player's slot are variables.

   What is checked
   - SHA-256 and HMAC against published answers (FIPS 180-4 "abc", RFC 4231 case 2), then every vector's tag
   - every UMS1 datagram of the file is accepted or refused for the reason the file gives
   - the bytes this player sends are the file's bytes: its Hello, its Vote, its Reach, its probe, the proof, the
     acknowledgement of a plan
   - the roster is installed whole or not at all, for each refusal the file lists
   - the plan, its refusals, the commit; a player left out of the voters
   - the frozen cases on a clock, adapting the obsolete tenure disarm rule to re-registration
   - beyond the file: a wrong sender address, a datagram for someone else, Retire, the 45 s limit, the host coming back */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "unc_migrate.c"
#include "migrate_vectors.inc"

#define COUNT(a) ((int)(sizeof(a)/sizeof((a)[0])))
typedef struct{U32 ip,port;int n;U8 bytes[MIG_HEAD+MIG_CHUNK+MIG_TAG_BYTES];}Sent;
static Sent sent[4096];static int sent_count;
static char reliable[16][64];static int reliable_count;
static int test_mode=1,crash_test,self_slot=V_SELF;static U64 self_xuid;
int mig_env_send(U32 ip,U32 port,const U8*b,int n){
 assert(n>0&&n<=(int)sizeof(sent[0].bytes)&&sent_count<COUNT(sent));
 Sent*s=&sent[sent_count++];s->ip=ip;s->port=port;s->n=n;memcpy(s->bytes,b,(size_t)n);return 1;
}
void mig_env_reliable(const char*t){assert(reliable_count<COUNT(reliable)&&strlen(t)<64);strcpy(reliable[reliable_count++],t);}
int mig_env_test_mode(void){return test_mode;}
int mig_env_crash_test(void){return crash_test;}
int mig_env_self(void){return self_slot;}
int mig_env_host(U32 ip,U32 port){return (ip==0xc0a8010au||ip==0xc0a8010bu)&&port==4976;}
int mig_env_is_me(U64 x){return x&&x==self_xuid;}

static const VSlot*slot_of(int s){for(int i=0;i<COUNT(v_slots);++i)if(v_slots[i].slot==s)return &v_slots[i];assert(0);return 0;}
/* a command line of the file: the T is the game's, the words after it are ours */
static int command(const char*line){
 char copy[256];const char*w[40];int n=0;
 assert(strlen(line)<sizeof(copy));strcpy(copy,line);
 for(char*p=strtok(copy," ");p;p=strtok(0," ")){assert(n<40);w[n++]=p;}
 if(n&&!strcmp(w[0],"T"))return mig_command(n-1,w+1,1000);
 return mig_command(n,w,1000);
}
static void fresh(void){mig_reset();sent_count=reliable_count=0;test_mode=1;crash_test=0;self_slot=V_SELF;assert(hex_number(slot_of(V_SELF)->xuid,16,16,&self_xuid));}
static void install(void){
 fresh();
 for(int i=0;v_bootstrap[i];++i)assert(command(v_bootstrap[i])==MIG_OK);
 assert(mig_state()==MIG_STANDBY&&CURRENT.roster.open&&CURRENT.roster.epoch==V_EPOCH&&CURRENT.roster.self==V_SELF&&CURRENT.roster.host==V_HOST&&CURRENT.roster.mask==v_participants&&CURRENT.have_token);
}
static void arm(void){install();assert(command(v_plan)==MIG_OK&&command(v_plan_commit)==MIG_OK&&CURRENT.plan.committed);}
/* a datagram from its sender's own address; the verdict */
static int give_from(const U8*b,int n,U32 now,U32 ip,U32 port){
 U32 r=mig_status[ST_REFUSED],t=mig_status[ST_TAKEN];
 assert(mig_receive(ip,port,b,n,now)==1);
 if(mig_status[ST_REFUSED]!=r)return mig_last();
 assert(mig_status[ST_TAKEN]==t+1);return MIG_OK;
}
static int give(const U8*b,int n,U32 now){const VSlot*s=slot_of(b[12]);return give_from(b,n,now,s->ip,s->port);}
static const VGram*find(const VGram*list,int count,int op,int from,int to){
 for(int i=0;i<count;++i)if(list[i].bytes[14]==op&&list[i].bytes[12]==from&&list[i].bytes[13]==to)return &list[i];
 assert(0);return 0;
}
static const Sent*sent_to(int slot,const char*magic,int op,int from_index){
 const VSlot*s=slot_of(slot);
 for(int i=from_index;i<sent_count;++i)if(sent[i].ip==s->ip&&sent[i].port==s->port&&!memcmp(sent[i].bytes,magic,4)&&(op<0||sent[i].bytes[14]==op))return &sent[i];
 return 0;
}
static int same_bytes(const Sent*s,const VGram*g){return s&&s->n==g->n&&!memcmp(s->bytes,g->bytes,(size_t)g->n);}

static void test_hash(void){
 static const U8 abc[32]={0xba,0x78,0x16,0xbf,0x8f,0x01,0xcf,0xea,0x41,0x41,0x40,0xde,0x5d,0xae,0x22,0x23,0xb0,0x03,0x61,0xa3,0x96,0x17,0x7a,0x9c,0xb4,0x10,0xff,0x61,0xf2,0x00,0x15,0xad};
 static const U8 jefe[16]={0x5b,0xdc,0xc1,0x46,0xbf,0x60,0x75,0x4e,0x6a,0x04,0x24,0x26,0x08,0x95,0x75,0xc7};
 Sha s;U8 out[32],mac[16],long_input[200];
 sha_init(&s);sha_add(&s,(const U8*)"abc",3);sha_end(&s,out);assert(!memcmp(out,abc,32));
 hmac16((const U8*)"Jefe",4,(const U8*)"what do ya ",11,(const U8*)"want for nothing?",17,mac);assert(!memcmp(mac,jefe,16));
 /* a message longer than a block, added in two pieces and in one: the same */
 for(int i=0;i<200;++i)long_input[i]=(U8)(i*7);
 sha_init(&s);sha_add(&s,long_input,200);sha_end(&s,out);
 {Sha t;U8 again[32];sha_init(&t);sha_add(&t,long_input,61);sha_add(&t,long_input+61,139);sha_end(&t,again);assert(!memcmp(out,again,32));}
}
static void test_roster(void){
 install();
 assert(CURRENT.roster.slot[1].role==3&&CURRENT.roster.slot[2].role==2&&CURRENT.roster.slot[3].role==0&&CURRENT.roster.slot[1].ip==slot_of(1)->ip&&CURRENT.roster.slot[2].port==slot_of(2)->port);
 /* the same epoch again is refused and changes nothing */
 assert(command(v_bootstrap[0])==MIG_EPOCH&&CURRENT.roster.open&&mig_state()==MIG_STANDBY);
 for(int c=0;c<COUNT(v_boot_refuse);++c){
  const VBoot*b=&v_boot_refuse[c];int own_open=0,own_entries=0,own_close=0;
  fresh();test_mode=b->test_mode;
  for(int i=0;b->commands[i];++i){
   own_open|=!strncmp(b->commands[i],"T uncmig ",9);own_entries|=!strncmp(b->commands[i],"T uncmigs ",10);own_close|=!strncmp(b->commands[i],"T uncmige ",10);
  }
  if(!own_open)assert(command(v_bootstrap[0])==MIG_OK);
  if(!own_entries&&!own_open)for(int i=1;v_bootstrap[i];++i)if(!strncmp(v_bootstrap[i],"T uncmigs ",10))assert(command(v_bootstrap[i])==MIG_OK);
  for(int i=0;b->commands[i];++i)command(b->commands[i]);
  if(!own_close)for(int i=1;v_bootstrap[i];++i)command(v_bootstrap[i]);     /* the rest of a good roster does not rescue it */
  if(mig_state()!=MIG_IDLE||CURRENT.roster.open){printf("roster installed in spite of: %s\n",b->name);assert(0);}
 }
 /* this player's slot or identity is not the one the roster names */
 fresh();self_slot=1;assert(command(v_bootstrap[0])==MIG_IDENTITY);
 fresh();self_xuid^=1;
 for(int i=0;v_bootstrap[i];++i){int why=command(v_bootstrap[i]);if(!strncmp(v_bootstrap[i],"T uncmige ",10))assert(why==MIG_IDENTITY);}
 assert(mig_state()==MIG_IDLE&&!CURRENT.roster.open&&!CURRENT.have_token);
 /* the game does not know its slot (the console's case): its XUID in the addressed slot is what binds it */
 fresh();self_slot=-1;for(int i=0;v_bootstrap[i];++i)assert(command(v_bootstrap[i])==MIG_OK);
 assert(mig_state()==MIG_STANDBY&&CURRENT.roster.self==V_SELF);
 fresh();self_slot=-1;self_xuid=0;
 for(int i=0;v_bootstrap[i];++i){int why=command(v_bootstrap[i]);if(!strncmp(v_bootstrap[i],"T uncmige ",10))assert(why==MIG_IDENTITY);}
 assert(mig_state()==MIG_IDLE);
 /* a token for another slot or epoch */
 install();assert(command("T uncmigt 7 1 a0a1a2a3a4a5a6a7a8a9aaabacadaeaf")==MIG_SLOT&&command("T uncmigt 8 2 a0a1a2a3a4a5a6a7a8a9aaabacadaeaf")==MIG_EPOCH);
 assert(command("T uncmigx 1")==MIG_UNKNOWN);
}
static void as_recipient(const U8*b){CURRENT.roster.self=b[13];}
static void test_datagrams(void){
 for(int i=0;i<COUNT(v_ums1);++i){
  const VGram*g=&v_ums1[i];const VSlot*s=slot_of(g->bytes[12]);int op=g->bytes[14];
  arm();as_recipient(g->bytes);
  if(ums1_verdict(&CURRENT,s->ip,s->port,g->bytes,g->n)!=MIG_OK||((op==MIG_OP_OFFER||op==MIG_OP_VOTE||op==MIG_OP_READY||op==MIG_OP_CLAIM)&&election_verdict(g->bytes)!=MIG_OK)){
   printf("refused: %s\n",g->name);assert(0);
  }
 }
 for(int i=0;i<COUNT(v_ums1_refuse);++i){
  const VGram*g=&v_ums1_refuse[i];int why;
  arm();as_recipient(g->bytes);why=give(g->bytes,g->n,2000);
  /* the published-serial rule is the host's; a follower has no use for an Ack at all */
  if(why!=(g->why==MIG_SERIAL?MIG_NOT_OURS:g->why)){printf("verdict %d, expected %d: %s\n",why,g->why,g->name);assert(0);}
 }
 for(int i=0;i<COUNT(v_election);++i){
  const VGram*g=&v_election[i];const VSlot*s=slot_of(g->bytes[12]);
  arm();as_recipient(g->bytes);assert(ums1_verdict(&CURRENT,s->ip,s->port,g->bytes,g->n)==MIG_OK&&election_verdict(g->bytes)==MIG_OK);
 }
 for(int i=0;i<COUNT(v_election_refuse);++i){
  const VGram*g=&v_election_refuse[i];int why;
  arm();as_recipient(g->bytes);why=give(g->bytes,g->n,2000);
  if(why!=g->why){printf("verdict %d, expected %d: %s\n",why,g->why,g->name);assert(0);}
 }
 /* without a committed plan nothing of an election is taken */
 {const VGram*v=find(v_election,COUNT(v_election),MIG_OP_VOTE,V_FIRST,V_SELF);
  install();assert(give(v->bytes,v->n,2000)==MIG_ELECTORATE);
  install();assert(command(v_plan)==MIG_OK&&give(v->bytes,v->n,2000)==MIG_STATE);}
 /* the right bytes from the wrong port, and from the wrong address */
 {const VGram*g=&v_hello[0];const VSlot*s=slot_of(V_HOST);
  arm();assert(give_from(g->bytes,g->n,2000,s->ip,s->port+1)==MIG_ADDRESS&&give_from(g->bytes,g->n,2000,s->ip+1,s->port)==MIG_ADDRESS&&!CURRENT.run.last_host);
  assert(give(g->bytes,g->n,2000)==MIG_OK&&CURRENT.run.last_host==2000);}
 /* a good datagram for another player */
 {const VGram*g=find(v_ums1,COUNT(v_ums1),MIG_OP_VOTE,2,1);const VSlot*s=slot_of(1);U8 copy[64];
  arm();assert(g->n==64);memcpy(copy,g->bytes,64);
  /* the follower's own Vote, as if slot 1 had sent the same to slot 3: re-addressed and re-tagged with the session key */
  copy[12]=1;copy[13]=3;wr64(copy+32,CURRENT.roster.slot[1].xuid);hmac16(CURRENT.roster.key,16,copy,48,0,0,copy+48);
  assert(give_from(copy,64,2000,s->ip,s->port)==MIG_NOT_OURS&&CURRENT.peers[1].vote<0);}
 /* bytes that are not this protocol's are left to the caller; too short or too long ones of it are refused */
 arm();assert(!mig_receive(1,2,(const U8*)"T6IX1 pong",10,2000)&&!mig_receive(1,2,(const U8*)"UMS",3,2000));
 assert(give_from((const U8*)"UMS1....",8,2000,1,2)==MIG_FORM&&give_from((const U8*)"UMR1....",8,2000,1,2)==MIG_FORM);
 /* the host's Hello armed and unarmed are both only a Hello; an Echo answers the armed one's token */
 arm();sent_count=0;assert(give(v_hello[1].bytes,v_hello[1].n,3000)==MIG_OK&&give(v_hello[0].bytes,v_hello[0].n,3000)==MIG_OK&&CURRENT.plan.committed&&CURRENT.plan.election==V_ELECTION);
 {const Sent*e=sent_to(V_HOST,"UMS1",MIG_OP_ECHO,0);assert(e&&e->n==64&&e->bytes[12]==V_SELF&&e->bytes[15]==255&&rd32(e->bytes+28)==rd32(v_hello[0].bytes+28)&&!rd32(e->bytes+16)&&!rd64(e->bytes+40));
  as_recipient(e->bytes);assert(ums1_verdict(&CURRENT,slot_of(V_SELF)->ip,slot_of(V_SELF)->port,e->bytes,e->n)==MIG_OK);}
 /* Retire from the host on standby: nothing stands. Not once an offer does. */
 {const VGram*g=find(v_ums1,COUNT(v_ums1),MIG_OP_RETIRE,V_HOST,V_SELF),*o=find(v_ums1,COUNT(v_ums1),MIG_OP_OFFER,V_HOST,V_SELF);
  install();assert(give(g->bytes,g->n,2000)==MIG_OK&&mig_state()==MIG_IDLE&&!CURRENT.roster.open);       /* before any plan: discovery may start again */
  assert(command(v_bootstrap[0])==MIG_EPOCH); /* retired bootstrap cannot be replayed */
  install();assert(command(v_plan)==MIG_OK&&give(g->bytes,g->n,2000)==MIG_OK&&mig_state()==MIG_IDLE);
  assert(command(v_bootstrap[0])==MIG_EPOCH&&command(v_plan)==MIG_ROSTER&&command(v_plan_commit)==MIG_ROSTER);
  /* A newly authenticated roster may demote this Wii U to a non-participant. */
  {static const char*const out[]={"T uncmig 2 0 5e55100155aa0103 000102030405060708090a0b0c0d0e0f 0 2 f 8","T uncmigs 8 0 0110000100000aaa 1 3 192.168.1.10 4976",
    "T uncmigs 8 1 0110000100000bbb 1 3 192.168.1.11 4976","T uncmigs 8 2 0009000080000007 2 0 192.168.1.12 51200","T uncmigs 8 3 0110000100000ccc 0 0 192.168.1.13 4976",0};
   install();for(int i=0;out[i];++i)assert(command(out[i])==MIG_OK);
   assert(command("T uncmige 8 4")==MIG_ROSTER&&mig_state()==MIG_IDLE&&!CURRENT.roster.open);
   sent_count=0;mig_frame(900000,1);assert(!sent_count);
   arm();for(int i=0;out[i];++i)assert(command(out[i])==MIG_OK);
   assert(command("T uncmige 8 4")==MIG_ROSTER&&mig_state()==MIG_IDLE);}
  arm();assert(give(o->bytes,o->n,2000)==MIG_OK&&mig_state()==MIG_ELECTING&&mig_pending()&&give(g->bytes,g->n,2100)==MIG_STATE&&CURRENT.roster.open);}
}
static void test_sent_bytes(void){
 const VGram*hello=find(v_ums1,COUNT(v_ums1),MIG_OP_HELLO,V_SELF,V_HOST),*reach=find(v_ums1,COUNT(v_ums1),MIG_OP_REACH,V_SELF,V_HOST);
 U32 now=rd32(hello->bytes+28);U8 answer[19];
 /* the Hello: its token is the clock, so the clock is set to the file's token */
 install();assert(command(v_plan)==MIG_OK);
 CURRENT.run.sequence=rd32(v_umr1[0].bytes+15)-2;                           /* the probe to slot 1 is the second of the first round */
 mig_frame(now,1);
 assert(same_bytes(sent_to(V_HOST,"UMS1",MIG_OP_HELLO,0),hello));
 assert(sent_to(1,"UMS1",MIG_OP_HELLO,0)&&!sent_to(3,"UMS1",MIG_OP_HELLO,0)&&!sent_to(V_SELF,"UMS1",-1,0));
 /* the probe, the file's answer to it, and an answer from the host made here */
 assert(same_bytes(sent_to(1,"UMR1",-1,0),&v_umr1[0]));
 assert(give(v_umr1[1].bytes,v_umr1[1].n,now+40)==MIG_OK&&CURRENT.peers[1].heard==now+40);
 assert(give(v_umr1[1].bytes,v_umr1[1].n,now+50)==MIG_OK&&CURRENT.peers[1].heard==now+40);          /* the same answer again proves nothing new */
 {const Sent*p=sent_to(V_HOST,"UMR1",-1,0);assert(p&&p->n==19);memcpy(answer,p->bytes,19);answer[12]=V_HOST;answer[13]=V_SELF;answer[14]=1;
  assert(give(answer,19,now+60)==MIG_OK&&CURRENT.peers[V_HOST].heard);}
 /* Reach: the slots heard, to the host, a second after the last one */
 sent_count=0;mig_frame(now+1000,1);
 assert(same_bytes(sent_to(V_HOST,"UMS1",MIG_OP_REACH,0),reach));
 /* thirty seconds on, nobody has answered a probe since: the mask is empty */
 sent_count=0;mig_frame(now+31100,1);
 {const Sent*r=sent_to(V_HOST,"UMS1",MIG_OP_REACH,0);assert(r&&!rd32(r->bytes+20)&&rd32(r->bytes+16)==V_EPOCH);}
 /* a probe from slot 1 is answered, once a second at most */
 install();sent_count=0;memcpy(answer,v_umr1[1].bytes,19);answer[14]=0;
 assert(give(answer,19,5000)==MIG_OK&&give(answer,19,5500)==MIG_OK&&sent_count==1&&sent[0].n==19&&sent[0].bytes[12]==V_SELF&&sent[0].bytes[13]==1&&sent[0].bytes[14]==1&&!memcmp(sent[0].bytes+15,answer+15,4));
 assert(give(answer,19,6000)==MIG_OK&&sent_count==2);
}
static void test_plan(void){
 install();
 assert(command(v_plan)==MIG_OK&&reliable_count==1&&!strcmp(reliable[0],v_plan_ack)&&!CURRENT.plan.committed&&CURRENT.plan.mask==v_voters&&CURRENT.plan.count==1&&CURRENT.plan.order[0]==V_FIRST&&!mig_excluded());
 assert(command(v_plan)==MIG_OK&&reliable_count==2&&!strcmp(reliable[1],v_plan_ack));     /* the same plan again: answered again */
 for(int i=0;i<COUNT(v_plan_refuse);++i){
  int why=command(v_plan_refuse[i].command);
  if(why!=v_plan_refuse[i].why){printf("verdict %d, expected %d: %s\n",why,v_plan_refuse[i].why,v_plan_refuse[i].name);assert(0);}
 }
 assert(reliable_count==2&&CURRENT.plan.mask==v_voters&&CURRENT.plan.election==V_ELECTION);
 assert(command("T uncmigfc 7 4")==MIG_EPOCH&&command("T uncmigfc 8 3")==MIG_ROSTER&&!CURRENT.plan.committed);
 assert(command(v_plan_commit)==MIG_OK&&CURRENT.plan.committed);
 /* under one roster another plan is refused, a later election epoch too */
 assert(command("T uncmigf 7 4 00000006 1 1")==MIG_CONFLICT);
 /* no roster, no plan and no commit */
 fresh();assert(command(v_plan)==MIG_ROSTER&&command(v_plan_commit)==MIG_ROSTER);
 /* a candidate that cannot take the match over; the host as a voter; a voter that does not vote */
 install();assert(command("T uncmigf 7 3 00000006 1 2")==MIG_SLOT&&command("T uncmigf 7 3 00000007 1 1")==MIG_MASK&&command("T uncmigf 7 3 0000000e 1 1")==MIG_MASK&&!CURRENT.plan.have);
 /* left out of the voters: no acknowledgement, no vote, no following */
 install();assert(command("T uncmigf 7 3 00000002 1 1")==MIG_OK&&!reliable_count&&mig_excluded()&&command("T uncmigfc 7 3")==MIG_OK);
 {const VGram*o=find(v_ums1,COUNT(v_ums1),MIG_OP_OFFER,V_HOST,V_SELF);assert(give(o->bytes,o->n,2000)==MIG_MASK&&mig_state()==MIG_STANDBY);}
}
/* One scenario of the file, played to the follower: the host's Hello every half second while it lives, a frame every 100 ms. */
static void play(const VCase*c){
 const VGram*offer=find(v_ums1,COUNT(v_ums1),MIG_OP_OFFER,V_HOST,V_SELF),*vote1=find(v_election,COUNT(v_election),MIG_OP_VOTE,V_FIRST,V_SELF),
  *claim=find(v_election,COUNT(v_election),MIG_OP_CLAIM,V_FIRST,V_SELF),*ready=find(v_election,COUNT(v_election),MIG_OP_READY,V_FIRST,V_SELF),
  *mine=find(v_election,COUNT(v_election),MIG_OP_VOTE,V_SELF,V_FIRST);
 const VGram*retire=find(v_ums1,COUNT(v_ums1),MIG_OP_RETIRE,V_HOST,V_SELF);
 const VEvent*e=c->events;const U32 base=5000000;int host=1,own_vote=0,ended_at=-1,first_claim=-1,late_ready=0,retired=0;
 install();crash_test=c->crash_test;sent_count=0;
 for(int ms=0;ms<=20000;ms+=100){
  U32 now=base+(U32)ms;
  if(host&&ms%500==0)assert(give(v_hello[0].bytes,v_hello[0].n,now)==(CURRENT.roster.open?MIG_OK:MIG_STATE));
  for(;e->kind!=EV_STOP&&e->ms<=ms;++e){
   switch(e->kind){
   /* Retired commands and packets no longer have an installed session. */
   case EV_PLAN:assert(command(v_plan)==(retired?MIG_ROSTER:MIG_OK));break;
   case EV_COMMIT:if(e->slot==V_SELF)assert(command(v_plan_commit)==(retired?MIG_ROSTER:MIG_OK));break;
   case EV_OFFER:assert(give(offer->bytes,offer->n,now)==(retired?MIG_STATE:MIG_OK));break;
   case EV_ROSTER:assert(give(retire->bytes,retire->n,now)==MIG_OK&&mig_state()==MIG_IDLE);retired=1;
    assert(command("T uncmig 2 0 5e55100155aa0103 000102030405060708090a0b0c0d0e0f 0 2 f 8")==MIG_OK);break;
   case EV_HOST_GONE:host=0;break;
   /* another player's vote counts only against the plan this player holds committed; without the commit it is refused */
   case EV_VOTE:if(e->slot==V_SELF)own_vote=1;else assert(give(vote1->bytes,vote1->n,now)==(CURRENT.plan.committed?MIG_OK:MIG_STATE));break;
   case EV_CLAIM:
    /* The crash vector's Claim falls exactly on our first eligible vote
     * frame. A Claim arriving before that local vote cannot start its timer.
     * Exercise rejection, then the candidate's repeat after the vote. */
    if(CURRENT.run.vote<0){
     assert(give(claim->bytes,claim->n,now)==MIG_STATE&&!CURRENT.run.claim_at);
     mig_frame(now,host);
    }
    assert(give(claim->bytes,claim->n,now)==MIG_OK);if(first_claim<0)first_claim=ms;break;
   case EV_READY:{int why=give(ready->bytes,ready->n,now);if(c->end==MIG_DECIDED)assert(why==MIG_OK);else{assert(why==MIG_STATE);late_ready=1;}}break;
   }
  }
  mig_frame(now,host);
  if(ended_at<0&&mig_state()==MIG_ENDED)ended_at=ms;
  if(mig_state()==MIG_ELECTING)assert(mig_pending());
 }
 if(mig_state()!=(c->end==MIG_DISARMED?MIG_IDLE:c->end)){printf("state %d, expected %d: %s\n",mig_state(),c->end,c->name);assert(0);}
 /* its one vote went out exactly when the file has slot 2 vote, as the file's bytes */
 {const Sent*v=sent_to(V_FIRST,"UMS1",MIG_OP_VOTE,0);assert(own_vote?same_bytes(v,mine):!v);
  for(int i=0;i<sent_count;++i)if(!memcmp(sent[i].bytes,"UMS1",4)&&sent[i].bytes[14]==MIG_OP_VOTE)assert(sent[i].bytes[15]==V_FIRST&&sent[i].bytes[12]==V_SELF);}
 if(c->end==MIG_ENDED){assert(first_claim>=0&&ended_at>=first_claim+MIG_CLAIM_MS&&ended_at<=first_claim+MIG_CLAIM_MS+200);(void)late_ready;}
 if(c->end==MIG_DECIDED){
  MigDecision d,again;char proof[33];const VSlot*s=slot_of(V_SUCCESSOR);U64 x;
  assert(mig_decision(&d)&&!mig_decision(&again)&&d.slot==V_SUCCESSOR&&d.ip==s->ip&&d.port==s->port&&hex_number(s->xuid,16,16,&x)&&d.xuid==x&&!memcmp(d.session,CURRENT.roster.session,8));
  assert(mig_proof(v_challenge,base+20000,proof)&&!strcmp(proof,v_proof));
  assert(mig_proof(v_challenge+1,base+20000,proof)&&strcmp(proof,v_proof));
  assert(!mig_proof(v_challenge,CURRENT.run.ready_at+MIG_PROOF_MS+1,proof));               /* sixty seconds from the Ready */
  /* a roster from anyone but the host this election chose is refused; the new host's replaces everything */
  for(int k=0;k<COUNT(v_transition_refuse);++k){
   int seen=0;
   for(int i=0;v_transition_refuse[k].commands[i];++i)seen|=command(v_transition_refuse[k].commands[i])==MIG_SUCCESSOR;
   if(!seen||mig_state()!=MIG_DECIDED||CURRENT.roster.epoch!=V_EPOCH){printf("the next tenure began in spite of: %s\n",v_transition_refuse[k].name);assert(0);}
  }
  for(int i=0;v_transition[i];++i)assert(command(v_transition[i])==MIG_OK);
  assert(mig_state()==MIG_STANDBY&&CURRENT.roster.host==V_SUCCESSOR&&CURRENT.roster.epoch==V_EPOCH+1&&!CURRENT.plan.have&&CURRENT.have_token&&!mig_proof(v_challenge,base+20000,proof));
  /* the old election's vote goes on under the old roster, to slot 1 and the others of it, until 45 s from that election's opening, and no longer */
  {U32 opened=old.until-MIG_ELECTION_MS;assert(old.on&&opened>=base&&opened<base+20000);
   sent_count=0;mig_frame(base+20100,1);assert(same_bytes(sent_to(V_FIRST,"UMS1",MIG_OP_VOTE,0),mine)&&sent_to(V_HOST,"UMS1",MIG_OP_VOTE,0)&&!sent_to(3,"UMS1",MIG_OP_VOTE,0));
   {const Sent*h=sent_to(V_FIRST,"UMS1",MIG_OP_HELLO,0);assert(h&&!memcmp(h->bytes+4,CURRENT.roster.session,8)&&memcmp(h->bytes+4,old.roster.session,8));}   /* the new roster's own Hello beside it */
   sent_count=0;mig_frame(old.until-1,1);assert(sent_to(V_FIRST,"UMS1",MIG_OP_VOTE,0));
   sent_count=0;mig_frame(old.until,1);mig_frame(old.until+600,1);assert(!old.on&&!sent_to(V_FIRST,"UMS1",MIG_OP_VOTE,0));}
 }else{MigDecision d;char proof[33];assert(!mig_decision(&d)&&!mig_proof(v_challenge,base+20000,proof));}
}
static void test_limits(void){
 const VGram*offer=find(v_ums1,COUNT(v_ums1),MIG_OP_OFFER,V_HOST,V_SELF),*vote1=find(v_election,COUNT(v_election),MIG_OP_VOTE,V_FIRST,V_SELF),
  *ready=find(v_election,COUNT(v_election),MIG_OP_READY,V_FIRST,V_SELF),*claim=find(v_election,COUNT(v_election),MIG_OP_CLAIM,V_FIRST,V_SELF);
 const U32 t=9000000;
 /* an offer, the votes, and then nothing: over after 45 s, and a Ready after that revives nothing */
 arm();assert(give(offer->bytes,offer->n,t)==MIG_OK&&give(vote1->bytes,vote1->n,t)==MIG_OK);
 for(U32 ms=0;ms<MIG_ELECTION_MS;ms+=100){mig_frame(t+ms,0);assert(mig_state()==MIG_ELECTING&&CURRENT.run.vote==V_FIRST);}
 mig_frame(t+MIG_ELECTION_MS,0);assert(mig_state()==MIG_ENDED&&!mig_pending()&&give(ready->bytes,ready->n,t+MIG_ELECTION_MS+100)==MIG_STATE&&mig_state()==MIG_ENDED);
 /* a Ready from a candidate this player has not seen a majority for (its own vote alone is one of two) */
 arm();assert(give(offer->bytes,offer->n,t)==MIG_OK);mig_frame(t+100,0);assert(CURRENT.run.vote==V_FIRST&&give(ready->bytes,ready->n,t+200)==MIG_CANDIDATE&&mig_state()==MIG_ELECTING);
 /* ... and one without a Claim heard first, once the other vote is in */
 assert(give(vote1->bytes,vote1->n,t+300)==MIG_OK&&give(ready->bytes,ready->n,t+400)==MIG_OK&&mig_state()==MIG_DECIDED);
 /* a Ready before this player has voted: not taken */
 arm();assert(give(offer->bytes,offer->n,t)==MIG_OK&&give(vote1->bytes,vote1->n,t)==MIG_OK&&give(ready->bytes,ready->n,t+10)==MIG_CANDIDATE);
 /* a Claim or a Ready with no election here */
 arm();assert(give(claim->bytes,claim->n,t)==MIG_STATE&&give(ready->bytes,ready->n,t)==MIG_STATE&&mig_state()==MIG_STANDBY);
 /* crash test on: the host is silent, an election opens, the host is heard again before the vote, and it is called off */
 arm();crash_test=1;assert(give(v_hello[0].bytes,v_hello[0].n,t)==MIG_OK);
 mig_frame(t+MIG_SEEN_MS,0);assert(mig_state()==MIG_STANDBY);
 mig_frame(t+MIG_SEEN_MS+100,1);assert(mig_state()==MIG_STANDBY);                 /* game packets still arrive: the host is not gone */
 mig_frame(t+MIG_SEEN_MS+200,0);assert(mig_state()==MIG_ELECTING&&CURRENT.run.vote<0);
 assert(give(v_hello[0].bytes,v_hello[0].n,t+MIG_SEEN_MS+900)==MIG_OK&&mig_state()==MIG_STANDBY);
 mig_frame(t+MIG_SEEN_MS+1000,1);assert(mig_state()==MIG_STANDBY&&CURRENT.run.vote<0);
 /* ... and once the vote is cast the host's Hello changes nothing, and a new roster is refused until it ends */
 mig_frame(t+2*MIG_SEEN_MS+1100,0);assert(mig_state()==MIG_ELECTING);
 mig_frame(t+2*MIG_SEEN_MS+1100+MIG_VOTE_AFTER_MS,0);assert(CURRENT.run.vote==V_FIRST);
 assert(give(v_hello[0].bytes,v_hello[0].n,t+2*MIG_SEEN_MS+3000)==MIG_OK&&mig_state()==MIG_ELECTING&&CURRENT.run.vote==V_FIRST);
 assert(command("T uncmig 2 0 5e55100155aa0103 000102030405060708090a0b0c0d0e0f 1 2 6 8")==MIG_STATE&&CURRENT.roster.epoch==V_EPOCH);
 /* crash test off: silence opens nothing */
 arm();assert(give(v_hello[0].bytes,v_hello[0].n,t)==MIG_OK);
 for(U32 ms=0;ms<60000;ms+=500){mig_frame(t+ms,0);assert(mig_state()==MIG_STANDBY);}
 /* no plan, or an uncommitted one: an Offer opens nothing */
 install();assert(give(offer->bytes,offer->n,t)==MIG_STATE&&command(v_plan)==MIG_OK&&give(offer->bytes,offer->n,t)==MIG_STATE&&mig_state()==MIG_STANDBY);
 /* revision 4: the limits are judged in the packet handler too. A Ready 45 s after the election opened fails before any frame has run */
 arm();assert(give(offer->bytes,offer->n,t)==MIG_OK);mig_frame(t+100,0);assert(CURRENT.run.vote==V_FIRST&&give(vote1->bytes,vote1->n,t+200)==MIG_OK);
 assert(give(ready->bytes,ready->n,t+MIG_ELECTION_MS)==MIG_STATE&&mig_state()==MIG_ENDED);
 /* ... and one more than ten seconds after the first Claim; at ten seconds exactly it still counts */
 arm();give(offer->bytes,offer->n,t);mig_frame(t+100,0);give(vote1->bytes,vote1->n,t+200);
 assert(give(claim->bytes,claim->n,t+300)==MIG_OK&&give(ready->bytes,ready->n,t+300+MIG_CLAIM_MS)==MIG_STATE&&mig_state()==MIG_ENDED);
 arm();give(offer->bytes,offer->n,t);mig_frame(t+100,0);give(vote1->bytes,vote1->n,t+200);
 assert(give(claim->bytes,claim->n,t+300)==MIG_OK&&give(claim->bytes,claim->n,t+5000)==MIG_OK&&give(ready->bytes,ready->n,t+300+MIG_CLAIM_MS-1)==MIG_OK&&mig_state()==MIG_DECIDED);
 /* a Claim after the 45 s ends the election as well */
 arm();give(offer->bytes,offer->n,t);assert(give(claim->bytes,claim->n,t+MIG_ELECTION_MS)==MIG_STATE&&mig_state()==MIG_ENDED);
 /* the donor stays as a player (a better-ping takeover): an Offer with total 1 opens the election the same way */
 {const VGram*stay=0;for(int i=0;i<COUNT(v_election);++i)if(v_election[i].bytes[14]==MIG_OP_OFFER&&rd32(v_election[i].bytes+24)==1)stay=&v_election[i];
  assert(stay);arm();assert(give(stay->bytes,stay->n,t)==MIG_OK&&mig_state()==MIG_ELECTING&&CURRENT.run.planned==1&&CURRENT.run.offered==V_FIRST);}
 /* crash test: game packets of the host before the vote call the suspicion off, as its Hello does; after the vote they change nothing */
 arm();crash_test=1;assert(give(v_hello[0].bytes,v_hello[0].n,t)==MIG_OK);
 mig_frame(t+MIG_SEEN_MS+100,0);assert(mig_state()==MIG_ELECTING&&CURRENT.run.vote<0);
 mig_frame(t+MIG_SEEN_MS+200,1);assert(mig_state()==MIG_STANDBY&&CURRENT.run.vote<0);
 mig_frame(t+MIG_SEEN_MS+300,0);assert(mig_state()==MIG_ELECTING);mig_frame(t+MIG_SEEN_MS+300+MIG_VOTE_AFTER_MS,0);assert(CURRENT.run.vote==V_FIRST);
 mig_frame(t+MIG_SEEN_MS+2000,1);assert(mig_state()==MIG_ELECTING&&CURRENT.run.vote==V_FIRST);
 /* a failed election sends no more votes */
 arm();give(offer->bytes,offer->n,t);mig_frame(t+100,0);assert(CURRENT.run.vote==V_FIRST);mig_frame(t+MIG_ELECTION_MS,0);assert(mig_state()==MIG_ENDED);
 sent_count=0;mig_frame(t+MIG_ELECTION_MS+600,0);assert(!sent_to(V_FIRST,"UMS1",MIG_OP_VOTE,0));
}
#include "test_migrate_replacement.inc"
int main(void){
 assert(V_REVISION==5);
 test_hash();test_roster();test_datagrams();test_sent_bytes();test_plan();
 for(int i=0;i<COUNT(v_cases);++i)play(&v_cases[i]);
 test_limits();test_replacements();
 printf("PASS: unc_migrate against vectors.json revision %d (%s): %d + %d + %d + %d datagrams, %d roster refusals, %d plan refusals, %d scenarios\n",
  V_REVISION,v_sha256,COUNT(v_ums1),COUNT(v_ums1_refuse),COUNT(v_election),COUNT(v_election_refuse),COUNT(v_boot_refuse),COUNT(v_plan_refuse),COUNT(v_cases));
 return 0;
}
