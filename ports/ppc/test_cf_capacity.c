#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "cf_capacity.c"
/* Two game states (a server's and a client's), each with the game's own block of the old size behind its +4. On this
   host a pointer is wider than on the console, so the block pointer sits at +4 of a packed area as the code reads it. */
static U8 stock_server[CF_STOCK_BYTES],stock_client[CF_STOCK_BYTES];
static U8 bgs_server[64],bgs_client[64],tls[64],*bgs_now;
unsigned short native_bgs_slot=8;
static int natives,errors,existing;static char error_text[200],order[400];
static void set_block(U8*bgs,U8*block){memcpy(bgs+4,&block,sizeof block);}
static U8*get_block(U8*bgs){U8*p;memcpy(&p,bgs+4,sizeof p);return p;}
void*OSGetThreadSpecific(int slot){assert(slot==0);if(!bgs_now)return 0;memcpy(tls+native_bgs_slot,&bgs_now,sizeof bgs_now);return tls;}
void native_com_error(int type,const char*format,...){va_list a;va_start(a,format);assert(type==1);++errors;vsnprintf(error_text,sizeof error_text,format,a);va_end(a);}
const char*native_cf_set_name(int set){return set==5?"world":"other";}
/* The game's code never runs on a state that still has the game's own block. */
static void note(const char*what){++natives;strcat(order,what);assert(!bgs_now||!get_block(bgs_now)||cf_ours(get_block(bgs_now)));}
void saved_cf_init(void){note("i");}
void saved_cf_shutdown(void){note("s");}
void saved_cf_sort(void){note("o");}
void saved_cf_finalize(void){note("f");}
U32 saved_cf_version(const char*set,const char*field){assert(!strcmp(set,"world")&&!strcmp(field,"x"));note("v");return 7;}
void*saved_cf_get(int set,const char*name,int quiet){(void)set;(void)quiet;note("g");return existing&&!strcmp(name,"held")?(void*)order:0;}
void*saved_cf_register(int set,const char*name,U32 a,U32 b,U32 c,U32 d,U32 e,U32 f){
 assert(set==5&&a==1&&b==2&&c==3&&d==4&&e==5&&f==6&&name);note("r");return (void*)name;
}
U32 saved_cf_process(int set,int client,int a,void*before,void*after,int b,int c){
 assert(set==5&&client==1&&a==2&&before==(void*)order&&after==(void*)tls&&b==3&&c==4);note("p");return 9;
}
static U32*count_of(U8*block,int set){return (U32*)(block+CF_RECORDS+4+set*CF_STRIDE);}
int main(void){
 /* No game state on this thread, or one with no block yet: the game's own code runs, nothing is replaced. */
 bgs_now=0;unc_cf_shutdown();assert(natives==1);
 bgs_now=bgs_server;unc_cf_shutdown();assert(natives==2&&!get_block(bgs_server));
 /* The game points the state at its own block; the first call through any entry puts ours in its place. */
 set_block(bgs_server,stock_server);unc_cf_init();
 U8*server=get_block(bgs_server);assert(cf_ours(server)&&server==(U8*)cf_blocks[0]&&natives==3);
 bgs_now=bgs_client;set_block(bgs_client,stock_client);assert(unc_cf_version("world","x")==7);
 U8*client=get_block(bgs_client);assert(client==(U8*)cf_blocks[1]&&client!=server);
 /* A new match: the game sets its own block again; each state gets the block it had. */
 set_block(bgs_client,stock_client);unc_cf_sort();assert(get_block(bgs_client)==client);
 bgs_now=bgs_server;set_block(bgs_server,stock_server);unc_cf_finalize();assert(get_block(bgs_server)==server);
 /* Already ours: nothing changes. Arguments and results pass through. */
 unc_cf_shutdown();assert(get_block(bgs_server)==server);
 assert(unc_cf_process(5,1,2,order,tls,3,4)==9&&unc_cf_get(5,"x",1)==0);
 assert(unc_cf_register(5,"field",1,2,3,4,5,6)&&!errors);
 /* The game's blocks were never written. */
 for(unsigned i=0;i<sizeof stock_server;++i)assert(!stock_server[i]&&!stock_client[i]);
 /* 159 fields: the 160th registers, with no lookup first. */
 *count_of(server,5)=CF_CAPACITY-1;order[0]=0;assert(unc_cf_register(5,"last",1,2,3,4,5,6)&&!strcmp(order,"r")&&!errors);
 /* 160 fields: a new one stops with the set and the field named, and the game's register code is not reached. */
 *count_of(server,5)=CF_CAPACITY;order[0]=0;assert(!unc_cf_register(5,"one_more",1,2,3,4,5,6));
 assert(errors==1&&!strcmp(order,"g")&&!strcmp(error_text,"Client field set 'world' is full (160 fields): cannot register one_more"));
 /* A field the full set already holds is updated in place: it goes through. */
 existing=1;order[0]=0;assert(unc_cf_register(5,"held",1,2,3,4,5,6)&&!strcmp(order,"gr")&&errors==1);
 /* Another set of the same state is not full, and the client's world set is its own. */
 *count_of(server,4)=CF_CAPACITY;order[0]=0;assert(unc_cf_register(5,"held",1,2,3,4,5,6)&&errors==1);
 bgs_now=bgs_client;order[0]=0;assert(unc_cf_register(5,"new",1,2,3,4,5,6)&&!strcmp(order,"r")&&errors==1);
 /* A seventh game state has no block left: the error, and the set code is not run on a block of the old size. */
 {static U8 extra_stock[6][8],extra_bgs[6][64];int before=natives;
  for(int i=0;i<4;++i){bgs_now=extra_bgs[i];set_block(extra_bgs[i],extra_stock[i]);unc_cf_init();assert(get_block(extra_bgs[i])==(U8*)cf_blocks[2+i]);}
  assert(natives==before+4&&errors==1);
  bgs_now=extra_bgs[4];set_block(extra_bgs[4],extra_stock[4]);unc_cf_init();
  assert(natives==before+4&&errors==2&&get_block(extra_bgs[4])==extra_stock[4]&&strstr(error_text,"more than 6 game states"));
  assert(!unc_cf_get(5,"x",0)&&!unc_cf_register(5,"x",1,2,3,4,5,6)&&natives==before+4&&errors==4);}
 printf("PASS: client-field capacity (each game state gets its bigger block at every entry and keeps it, 160 fields register, the 161st stops by name, an existing field still updates)\n");
 return 0;
}
