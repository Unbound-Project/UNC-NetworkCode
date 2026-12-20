#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "mm_vote.c"
U8 native_lobby[1];volatile U32 active;U32 pc_party_enabled;HostAdr peer={0x0a000001,4976,0,3,4,0,0};
static MMPlaylist pool={"tdm","Test","tdm,dom","mp_a,mp_b,mp_c",""};static char rev[17]="0123456789abcdef";static U32 gen=1;
static int enabled=1,hosting=1,inparty=1,authorized=1,stock_writes,stock_reads;static int prev_idx=0,next_idx=4;
const MMPlaylist*unc_mm_pool(void){return &pool;}const char*unc_mm_revision(void){return rev;}U32 unc_mm_generation(void){return gen;}
int host_party_enabled(void){return hosting&&enabled;}
int mm_vote_enabled(U8*p){return p==native_lobby&&enabled;}
int mm_vote_indices(U8*p,int*a,int*b){*a=prev_idx;*b=next_idx;return mm_vote_enabled(p);}
int native_party_in(void*p){return inparty;}int native_party_host(void*p){return hosting;}int mm_packet_from_host(U8*p,const HostAdr*a){return authorized;}
void saved_mm_vote_write(U8*p,int c,HostMsg*m){++stock_writes;}void saved_mm_vote_done(U8*p,int c,HostMsg*m,const HostAdr*a){++stock_reads;}
void native_data(HostMsg*m,const void*d,int n){U8*buf=*(U8**)(m->bytes+8);U32 at=word(m,0x14);memcpy(buf+at,d,n);*(U32*)(m->bytes+0x14)=at+n;}
void Dvar_SetFromStringByName(const char*k,const char*v){}
static void setup(HostMsg*m,U8*b,int size){memset(m,0,sizeof(*m));*(U8**)(m->bytes+8)=b;*(U32*)(m->bytes+0x10)=128;*(U32*)(m->bytes+0x14)=size;*(U32*)(m->bytes+0x1c)=size;}
static void read(HostMsg*m){*(U32*)(m->bytes+0x1c)=3;mm_vote_done(native_lobby,0,m,&peer);}
int main(void){HostMsg m;U8 b[128]={0};int a,c;
 setup(&m,b,3);mm_vote_write(native_lobby,0,&m);assert(word(&m,0x14)==27&&!memcmp(b+3,"UCV10123456789abcdef",20)&&b[23]==0&&b[25]==4);
 hosting=0;active=pc_party_enabled=1;read(&m);assert(mm_vote_remote(&a,&c)==1&&a==0&&c==4&&word(&m,0x1c)==27);
 b[7]='f';read(&m);assert(mm_vote_remote(&a,&c)==-1);b[7]='0';
 b[25]=6;read(&m);assert(mm_vote_remote(&a,&c)==-1);b[25]=4;
 for(int len=1;len<24;++len){*(U32*)(m.bytes+0x14)=3+len;read(&m);assert(mm_vote_remote(&a,&c)==-1);}
 *(U32*)(m.bytes+0x14)=27;b[3]='X';read(&m);assert(mm_vote_remote(&a,&c)==-1);b[3]='U';read(&m);assert(mm_vote_remote(&a,&c)==1);
 ++gen;assert(mm_vote_remote(&a,&c)==-1);authorized=0;read(&m);assert(mm_vote_remote(&a,&c)==-1);authorized=1;
 *(U32*)(m.bytes+0x14)=3;read(&m);assert(mm_vote_remote(&a,&c)==0);
 rev[0]=0;hosting=1;setup(&m,b,3);mm_vote_write(native_lobby,0,&m);assert(!memcmp(b+7,"0000000000000000",16));hosting=0;read(&m);assert(mm_vote_remote(&a,&c)==1);
 hosting=1;enabled=0;setup(&m,b,3);mm_vote_write(native_lobby,0,&m);assert(word(&m,0x14)==3);enabled=1;
 setup(&m,b,120);mm_vote_write(native_lobby,0,&m);assert(word(&m,0)==1&&word(&m,0x14)==120);
 assert(stock_writes==4&&stock_reads>25);
 puts("PASS: UCV1 raw trailer parity, authoritative candidates, source/revision/bounds/truncation rejection, session reset, legacy fallback, capacity and native passthrough");return 0;}
