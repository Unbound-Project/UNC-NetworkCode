/* Reliable roster changes, falling back to a held ballot, and second
 * handoffs. The earlier wire vectors remain unchanged. */
static const char *const fresh_seats[]={
 "T uncmig 2 0 5e55100155aa0103 101112131415161718191a1b1c1d1e1f 0 2 1f 8",
 "T uncmigs 8 0 0110000100000aaa 1 3 192.168.1.10 4976",
 "T uncmigs 8 1 0110000100000bbb 1 3 192.168.1.11 4976",
 "T uncmigs 8 2 0009000080000007 2 2 192.168.1.12 51200",
 "T uncmigs 8 3 0110000100000ccc 0 0 203.0.113.23 20998",
 "T uncmigs 8 4 0110000100000ddd 1 3 192.168.1.14 4976",
 "T uncmige 8 5",
 "T uncmigt 8 2 b0b1b2b3b4b5b6b7b8b9babbbcbdbebf"
};
static const char proposal[]="T uncmigf 8 4 00000016 2 1 4";
static const char commit[]="T uncmigfc 8 4";
static void replacement(void){
 for(int i=0;i<COUNT(fresh_seats);++i)assert(command(fresh_seats[i])==MIG_OK);
}
static int replace_seat(int seat,const char*row){
 for(int i=0;i<6;++i)assert(command(i==seat+1?row:fresh_seats[i])==MIG_OK);
 return command(fresh_seats[6]);
}
static void packet_for(const Migration*m,U8*b,int sender,int op){
 const Roster*r=&m->roster;
 int candidate=op==MIG_OP_HELLO||op==MIG_OP_RETIRE?255:m->plan.order[0];
 memset(b,0,64);memcpy(b,"UMS1",4);memcpy(b+4,r->session,8);
 b[12]=(U8)sender;b[13]=(U8)r->self;b[14]=(U8)op;b[15]=(U8)candidate;
 wr32(b+16,op==MIG_OP_RETIRE?r->epoch:m->plan.election);
 if(op!=MIG_OP_RETIRE)wr32(b+20,m->plan.mask);
 if(op==MIG_OP_HELLO)wr32(b+28,100);
 wr64(b+32,r->slot[sender].xuid);
 if(candidate!=255)wr64(b+40,r->slot[candidate].xuid);
 hmac16(r->key,16,b,48,0,0,b+48);
}
static int incoming(const Migration*m,int sender,int op,U32 now){
 U8 b[64];const MigSlot*s=&m->roster.slot[sender];
 packet_for(m,b,sender,op);
 return give_from(b,64,now,s->ip,s->port);
}
static int sent_hello(const Migration*m,int to){
 for(int i=0;i<sent_count;++i){
  const U8*b=sent[i].bytes;
  if(sent[i].n!=64||b[13]!=to||b[14]!=MIG_OP_HELLO||memcmp(b+4,m->roster.session,8))continue;
  U8 tag[16];hmac16(m->roster.key,16,b,48,0,0,tag);
  assert(!memcmp(tag,b+48,16));return 1;
 }
 return 0;
}
/* The donor owns this test. Observe actual outbound datagrams rather than
 * applying the donor's clock to inbound packets on the follower. */
static int donor_confirms(U32 now,U32 answered,U32 seen){
 return answered&&seen&&now-seen<=1500&&(int)(seen-answered)>=700;
}
static void paired_control(void){
 U32 answered=0,seen=0;
 for(U32 now=1000;now<=2000;now+=500){
  sent_count=0;mig_frame(now,1);
  if(sent_hello(&REPLACEMENT,0)&&!answered)answered=now;
  if(sent_hello(&CURRENT,0))seen=now;
  assert(seen==now&&answered==1000);
  assert(sent_hello(&REPLACEMENT,4)&&!sent_hello(&CURRENT,4));
  for(int i=0;i<sent_count;++i)assert(sent[i].bytes[13]!=3);  /* relayed */
  assert(donor_confirms(now,answered,seen)==(now==2000));
 }
 assert(!donor_confirms(1700,answered,1699)&&donor_confirms(1700,answered,1700));
 assert(donor_confirms(3500,answered,seen)&&!donor_confirms(3501,answered,seen));
}
static MigDecision decide(U32 now){
 int candidate=CURRENT.plan.order[0];
 MigDecision d;
 assert(incoming(&CURRENT,CURRENT.roster.host,MIG_OP_OFFER,now)==MIG_OK);
 mig_frame(now+1,0);
 assert(CURRENT.run.vote==candidate&&!mig_replacement_epoch());
 assert(incoming(&CURRENT,candidate,MIG_OP_VOTE,now+2)==MIG_OK);
 assert(incoming(&CURRENT,candidate,MIG_OP_READY,now+3)==MIG_OK);
 assert(mig_decision(&d)&&!mig_decision(&d)&&d.slot==candidate);
 return d;
}
static void test_replacements(void){
 U8 b[64];char proof[33];
 arm();
 assert(command("T uncmig 2 0 5e55100155aa0102 101112131415161718191a1b1c1d1e1f 0 2 1f 8")==MIG_SESSION);
 assert(command("T uncmig 2 0 5e55100155aa0103 101112131415161718191a1b1c1d1e1f 0 2 1f 6")==MIG_EPOCH);
 assert(replace_seat(0,"T uncmigs 8 0 0110000100000eee 1 3 192.168.1.10 4976")==MIG_IDENTITY);
 assert(replace_seat(0,"T uncmigs 8 0 0110000100000aaa 1 3 192.168.1.11 4976")==MIG_IDENTITY);
 assert(replace_seat(2,"T uncmigs 8 2 0009000080000007 2 2 192.168.1.12 51201")==MIG_IDENTITY);
 assert(command(fresh_seats[0])==MIG_OK);
 assert(command("T uncmigs 8 2 0009000080000007 2 2 198.51.100.22 51200")==MIG_ADDRESS);
 assert(command("T uncmigs 8 2 0009000080000007 2 3 192.168.1.12 51200")==MIG_SLOT);
 assert(command(fresh_seats[6])==MIG_COUNT&&CURRENT.plan.committed&&!mig_replacement_epoch());

 replacement();assert(mig_replacement_epoch()==8&&CURRENT.roster.epoch==7);
 assert(command(proposal)==MIG_OK&&!strcmp(reliable[1],"uncmigfa 8 4"));
 assert(command(v_plan)==MIG_OK&&!strcmp(reliable[2],"uncmigfa 7 3"));
 assert(command("T uncmigt 8 2 00000000000000000000000000000000")==MIG_CONFLICT);
 assert(command("T uncmigfc 8 3")==MIG_EPOCH&&command(v_plan_commit)==MIG_OK&&mig_replacement_epoch()==8);
 paired_control();
 sent_count=0;
 assert(incoming(&REPLACEMENT,0,MIG_OP_HELLO,2100)==MIG_OK);
 assert(CURRENT.run.last_host==0&&REPLACEMENT.run.last_host==2100&&sent_count==1);
 assert(!memcmp(sent[0].bytes+4,REPLACEMENT.roster.session,8));
 memcpy(b,v_umr1[1].bytes,19);memcpy(b+4,REPLACEMENT.roster.session,8);
 wr32(b+15,REPLACEMENT.peers[1].probe_token);
 assert(give(b,19,2110)==MIG_OK&&REPLACEMENT.peers[1].heard==2110&&!CURRENT.peers[1].heard);
 packet_for(&REPLACEMENT,b,0,MIG_OP_RETIRE);
 b[63]^=1;assert(give(b,64,2120)==MIG_TAG&&mig_replacement_epoch()==8);
 assert(incoming(&REPLACEMENT,0,MIG_OP_OFFER,2150)==MIG_STATE&&!mig_pending());
 assert(incoming(&CURRENT,0,MIG_OP_HELLO,2200)==MIG_OK&&CURRENT.run.last_host==2200);
 /* Old donor leaves before agreement. The added player is outside the vote. */
 sent_count=0;MigDecision first=decide(2300);
 assert(first.slot==1&&command(commit)==MIG_ROSTER&&!memcmp(first.session,CURRENT.roster.session,8));
 for(int i=0;i<sent_count;++i)assert(sent[i].bytes[13]!=4);
 assert(mig_proof(v_challenge,2310,proof)&&!strcmp(proof,v_proof));

 /* The successor's own bootstrap can restart numbering at 1. */
 static const char*const second[]={
  "T uncmig 2 0 5e55100155aa0104 202122232425262728292a2b2c2d2e2f 1 2 7 1",
  "T uncmigs 1 0 0110000100000fff 1 3 192.168.1.15 4976",
  "T uncmigs 1 1 0110000100000bbb 1 3 192.168.1.11 4976",
  "T uncmigs 1 2 0009000080000007 2 2 192.168.1.12 51200",
  "T uncmige 1 3", "T uncmigt 1 2 303132333435363738393a3b3c3d3e3f",
  "T uncmigf 1 1 00000005 1 0", "T uncmigfc 1 1"
 };
 for(int i=0;i<COUNT(second);++i)assert(command(second[i])==MIG_OK);
 MigDecision again=decide(2500);
 assert(again.ip==0xc0a8010fu&&again.xuid!=first.xuid&&mig_proof_target(again.ip,again.port));
 assert(mig_proof(v_challenge,2510,proof)&&strcmp(proof,v_proof));

 /* Completing the replacement includes the late seat and rejects stale traffic. */
 arm();replacement();assert(command(proposal)==MIG_OK);
 packet_for(&CURRENT,b,0,MIG_OP_RETIRE);
 assert(command(commit)==MIG_OK&&!mig_replacement_epoch()&&CURRENT.roster.epoch==8);
 assert(give(b,64,2000)==MIG_SESSION&&command(v_plan_commit)==MIG_ROSTER);
 sent_count=0;decide(3000);
 int to_late=0;
 for(int i=0;i<sent_count;++i)if(sent[i].bytes[13]==4&&sent[i].bytes[14]==MIG_OP_VOTE)++to_late;
 assert(to_late==1);

 /* Retire is bound to exactly one authenticated session. */
 arm();replacement();assert(incoming(&REPLACEMENT,0,MIG_OP_RETIRE,1500)==MIG_OK);
 assert(!mig_replacement_epoch()&&CURRENT.plan.committed&&command(fresh_seats[0])==MIG_EPOCH);
 arm();replacement();assert(command(proposal)==MIG_OK);
 assert(incoming(&CURRENT,0,MIG_OP_RETIRE,1500)==MIG_OK&&CURRENT.roster.epoch==8&&!CURRENT.plan.committed);
 assert(command(commit)==MIG_OK&&CURRENT.plan.committed);
 arm();assert(incoming(&CURRENT,0,MIG_OP_RETIRE,1500)==MIG_OK&&mig_state()==MIG_IDLE);
 replacement();assert(CURRENT.roster.epoch==8&&!mig_replacement_epoch());
 /* A changed voter or departed candidate invalidates the old electorate. */
 arm();assert(replace_seat(1,"T uncmigs 8 1 0110000100000ffe 1 3 192.168.1.11 4976")==MIG_OK);
 assert(CURRENT.roster.epoch==8&&!CURRENT.plan.have&&!mig_replacement_epoch());
 arm();assert(command("T uncmig 2 0 5e55100155aa0103 101112131415161718191a1b1c1d1e1f 0 2 15 8")==MIG_OK);
 assert(command(fresh_seats[1])==MIG_OK&&command(fresh_seats[3])==MIG_OK&&command(fresh_seats[5])==MIG_OK);
 assert(command("T uncmige 8 3")==MIG_OK&&CURRENT.roster.mask==0x15&&!CURRENT.plan.have);
 arm();replacement();crash_test=1;
 assert(incoming(&CURRENT,0,MIG_OP_HELLO,2000)==MIG_OK);
 mig_frame(7501,0);assert(mig_pending()&&!mig_replacement_epoch());
 mig_frame(8901,0);assert(CURRENT.run.vote==1);
 mig_reset();assert(!mig_has_session()&&!mig_replacement_epoch());
 puts("PASS F148 held and pending rosters, donor timing, replacement, loss, late join, two handoffs and crash election");
}
