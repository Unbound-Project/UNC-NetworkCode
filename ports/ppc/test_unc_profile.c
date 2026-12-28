/* Host test of unc_profile.c (F119). The game's routines and the system's file calls are stand-ins: a small file
   system in memory (folders, files, a content root that a console cannot write, a card that can be absent, failures
   on request), a stats definition whose reset fills a pattern, and the three game routines the hooks stand in front
   of, which only count their calls. The linked PowerPC is run by verify_profile.py, not here. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include "unc_profile.c"

enum{FILES=16,DIRS=32};
typedef struct{char name[240];U8 data[TOTAL+128];int size,used;}File;
static File files[FILES];
static char dirs[DIRS][240];
static int cemu=1,card=1,fs_exports=1,fail_write,fail_rename_to_file,opens,writes,renames,adds;
static int main_thread=1,hosting,primary=0,controller_of_primary=0,definition_version=239,act_ok=1,match;
static U32 clock_ms=1000;
static char home_text[8],unlock_text[8],profile_dvar[32],commands[256];
static int game_reset_calls,game_have_calls;
static int game_buffer_calls,game_can_calls,game_write_calls,version_sets;static U32 version_value;
static U8 game_block[16];
volatile U32 active,session_modes=2;
volatile U8 client_ui[4*0x464];
static int definition_object=1;
void*volatile native_stats_ddl=&definition_object,*volatile native_stats_version_dvar=(void*)&version_value;

int Sys_IsMainThread(void){return main_thread;}
int host_enabled(void){return hosting;}
static int policy=-1,cac_lock,seeds,no_table;
int unc_effective_unlock(void){return policy>=0?policy:unc_local_unlock();}
int unc_class_editor_lock(void){return cac_lock;}
int unc_seed_classes(int c,U8*settings,U8*stats){
 assert(c==owner&&settings!=classes[slot]&&stats!=sets[0]);++seeds;
 settings[500]=0x6b;stats[45000]=0x6c;return !no_table;
}
int primary_client(void){return primary;}
int client_controller(int local){assert(local==primary);return controller_of_primary;}
int Dvar_GetInt(const void*d){assert(d==(void*)&version_value);return 10;}
void*Dvar_FindVar(const char*n){if(!strcmp(n,"ub_unc_unlock_all"))return unlock_text[0]?(void*)unlock_text:0;assert(!strcmp(n,"ub_unc_home"));return home_text[0]?(void*)home_text:0;}
const char*mm_dvar_text(const void*d){return (const char*)d;}
static char ach_dvar[8];
void Dvar_SetFromStringByName(const char*n,const char*v){if(!strcmp(n,"ub_unc_ach_mp")){strcpy(ach_dvar,v);return;}if(!strcmp(n,"ub_unc_unlock_all")){strcpy(unlock_text,v);return;}assert(!strcmp(n,"ub_unc_profile"));strcpy(profile_dvar,v);}
U32 Sys_Milliseconds(void){return clock_ms;}
U8*saved_stats_buffer(int c,const char*f,const char*fn,int line,int loc,int verify){(void)c;(void)f;(void)fn;(void)line;(void)loc;(void)verify;++game_buffer_calls;return game_block;}
int saved_can_stat(int c){(void)c;++game_can_calls;return 0;}
int saved_write_stats(int c){(void)c;++game_write_calls;return 7;}
void saved_reset_stats(int c,int f,int r){(void)c;(void)f;(void)r;++game_reset_calls;}
/* F124: the game's settings buffers (one per controller) and their size; 0 until the class tests, so everything before them runs without class sets */
static U8 game_exe[4][0x7d3];static int exe_size,cac_calls;static char cac_state;
unsigned long long saved_cac_root(int c){++cac_calls;return (unsigned long long)(U32)(__UINTPTR_TYPE__)game_exe[c]<<32|(U32)(__UINTPTR_TYPE__)&cac_state;}
U8*saved_exe_buffer(int c){return game_exe[c];}
int gamer_exe_size(void){return exe_size;}
static char messages[256];
void native_game_message(int local,const char*text){char b[128];snprintf(b,sizeof b,"%d:%s;",local,text);strcat(messages,b);}
const char*native_va(const char*f,...){static char b[256];va_list a;va_start(a,f);vsnprintf(b,sizeof b,f,a);va_end(a);return b;}
int native_have_all_stats(int c){(void)c;++game_have_calls;return 0;}
static int zr_fetched;static U8 zr_stock_set[SET];
const U8*zr_retail_set(int c,int l,int v){assert(c==owner&&!l&&!v);return zr_stock_set;}
int native_have_stats(int c,int l){(void)c;(void)l;++game_have_calls;return zr_fetched;}
/* the definition's reset: the version in the first two bytes, then a pattern */
void native_ddl_reset(U8*b,int n,void*def){assert(def==&definition_object&&n==STATS);for(int i=0;i<n;++i)b[i]=(U8)(i*7+3);b[0]=(U8)definition_version;b[1]=(U8)(definition_version>>8);}
int native_ddl_header_version(const U8*b){return b[0]|b[1]<<8;}
void native_command(int local,int controller,const char*text,int remote){assert(local==-1&&controller==owner&&!remote&&mounted);strcat(commands,text);strcat(commands,";");}
void native_set_player_stat(int controller,int n,const char**p,U8*b,U32 v){
 assert(controller==owner&&n==3&&!strcmp(p[0],"PlayerStatsList")&&!strcmp(p[1],"STATS_VERSION")&&!strcmp(p[2],"StatValue")&&b==sets[0]&&mounted);
 ++version_sets;b[100]=(U8)v;
}

/* ---- the file system ---- */
static int is_dir(const char*p){if(!strcmp(p,"/vol/content")||(card&&!strcmp(p,"/vol/external01")))return 1;for(int i=0;i<DIRS;++i)if(!strcmp(dirs[i],p))return 1;return 0;}
static int parent_ok(const char*p){char b[240];strcpy(b,p);char*s=strrchr(b,'/');assert(s);*s=0;return is_dir(b);}
static int read_only(const char*p){return (!cemu&&!strncmp(p,"/vol/content",12))||(!card&&!strncmp(p,"/vol/external01",15));}
static File*find(const char*p){for(int i=0;i<FILES;++i)if(files[i].used&&!strcmp(files[i].name,p))return files+i;return 0;}
static File*create(const char*p){File*f=find(p);if(!f){for(int i=0;i<FILES&&!f;++i)if(!files[i].used)f=files+i;assert(f);f->used=1;strcpy(f->name,p);}f->size=0;return f;}
static void t_init(void*b){assert(b==fs_block);}
static int t_add(void*c,int e){assert(c==fs_client&&e==-1);++adds;return 0;}
static int t_source(void*c,void*b,int type,void*out,int e){(void)c;(void)b;(void)out;assert(type==0&&e==-1);return card?0:-6;}
static int t_mount(void*c,void*b,void*src,char*out,U32 n,int e){(void)c;(void)b;(void)src;(void)e;assert(n>=32);strcpy(out,"/vol/external01");return 0;}
static int t_mkdir(void*c,void*b,const char*p,int e){
 (void)c;(void)b;(void)e;if(is_dir(p))return -5;if(read_only(p)||!parent_ok(p))return -17;
 for(int i=0;i<DIRS;++i)if(!dirs[i][0]){strcpy(dirs[i],p);return 0;}
 assert(0);return -1;
}
static struct{File*f;int write;}handles[4];
static int t_open(void*c,void*b,const char*p,const char*mode,int*fd,int e){
 (void)c;(void)b;(void)e;++opens;
 if(mode[0]=='r'){File*f=find(p);if(!f)return -6;handles[1].f=f;handles[1].write=0;*fd=1;return 0;}
 if(read_only(p)||!parent_ok(p))return -17;
 handles[2].f=create(p);handles[2].write=1;*fd=2;return 0;
}
static int t_close(void*c,void*b,int fd,int e){(void)c;(void)b;(void)e;assert(handles[fd].f);handles[fd].f=0;return 0;}
static int t_read(void*c,void*b,void*out,U32 size,U32 count,int fd,U32 flags,int e){
 (void)c;(void)b;(void)flags;(void)e;assert(size==1&&!handles[fd].write&&((unsigned long long)out&63)==0);
 File*f=handles[fd].f;U32 n=(U32)f->size<count?(U32)f->size:count;memcpy(out,f->data,n);return (int)n;
}
static int t_write(void*c,void*b,const void*in,U32 size,U32 count,int fd,U32 flags,int e){
 (void)c;(void)b;(void)flags;(void)e;assert(size==1&&handles[fd].write&&count<=sizeof(files[0].data)&&((unsigned long long)in&63)==0);++writes;
 File*f=handles[fd].f;if(fail_write){--fail_write;memcpy(f->data,in,count/2);f->size=(int)(count/2);return (int)(count/2);}
 memcpy(f->data,in,count);f->size=(int)count;return (int)count;
}
static int t_flush(void*c,void*b,int fd,int e){(void)c;(void)b;(void)e;assert(handles[fd].f);return 0;}
static int t_rename(void*c,void*b,const char*from,const char*to,int e){
 (void)c;(void)b;(void)e;++renames;File*f=find(from);if(!f)return -6;if(find(to))return -5;
 if(fail_rename_to_file&&!strstr(to,".bak")){--fail_rename_to_file;return -17;}
 strcpy(f->name,to);return 0;
}
static int t_remove(void*c,void*b,const char*p,int e){(void)c;(void)b;(void)e;File*f=find(p);if(!f)return -6;f->used=0;return 0;}
int pc_core_export(const char*n,void*out){
 static const struct{const char*n;void*f;}t[]={{"FSAddClient",t_add},{"FSInitCmdBlock",t_init},{"FSGetMountSource",t_source},{"FSMount",t_mount},{"FSMakeDir",t_mkdir},
  {"FSOpenFile",t_open},{"FSCloseFile",t_close},{"FSReadFile",t_read},{"FSWriteFile",t_write},{"FSFlushFile",t_flush},{"FSRename",t_rename},{"FSRemove",t_remove}};
 if(!fs_exports)return 0;
 for(unsigned i=0;i<sizeof t/sizeof*t;++i)if(!strcmp(t[i].n,n)){*(void**)out=t[i].f;return 1;}
 assert(0);return 0;
}
static U32 the_user(void){return 0x80000001u;}
int OSDynLoad_Acquire(const char*n,U32*h){assert(!strcmp(n,"nn_act.rpl"));if(!act_ok)return -1;*h=5;return 0;}
int OSDynLoad_FindExport(U32 h,int data,const char*n,void*out){assert(h==5&&!data&&!strcmp(n,"GetPersistentId__Q2_2nn3actFv"));*(void**)out=(void*)the_user;return 0;}

/* a new boot of the game: the module's own state as the loader leaves it; the file system is kept */
static void boot(void){
 policy=-1;cac_lock=seeds=no_table=0;
 mounted=0;owner=-1;loaded=file_state=writable=version=zombies=fs_state=last_rc=0;
 booted=slot=preference=preference_saved=switches=resets=0;memset(&other,0,sizeof other);unlock_all=0;unlock_text[0]=0;memset(parked,0,sizeof parked);game_reset_calls=game_have_calls=0;
 user=saved_crc=saves=failures=reads=gate=withheld=last_check=retry_at=fresh=0;home=0;sd_mount[0]=0;
 memset(sets,0xee,sizeof sets);
 active=0;session_modes=2;hosting=0;match=0;memset((void*)client_ui,0,sizeof client_ui);home_text[0]=0;profile_dvar[0]=0;commands[0]=0;
 game_buffer_calls=game_can_calls=game_write_calls=version_sets=0;opens=writes=renames=adds=0;clock_ms+=100000;
 ach_new=ach_known=ach_refused=0;ach_mp_read=0;memcpy(ach_mp,"00000",6);memset(class_set,0,sizeof class_set);memset(classes,0,sizeof classes);class_reads=class_saves=class_failures=0;class_rc=0;cac_calls=0;
}
static void wipe(void){memset(files,0,sizeof files);memset(dirs,0,sizeof dirs);}
static void set_match(int on){*(volatile U32*)(client_ui+8)=on?10:0;}
static void tick(U32 ms){clock_ms+=ms;unc_profile_frame();}
#define CONTENT "/vol/content/unbound/profiles/80000001/mp-earned-v239.ddl"
#define CARD "/vol/external01/unbound/profiles/80000001/mp-earned-v239.ddl"
static int holds(const char*name,const U8*stats){File*f=find(name);return f&&f->size==TOTAL&&!memcmp(f->data,"UNCP",4)&&!memcmp(f->data+HEAD,stats,STATS);}

int main(void){
 /* ---- nothing of UNC in use: the three routines are the game's, and no file is touched ---- */
 wipe();boot();
 for(int i=0;i<5;++i)tick(1000);
 assert(!mounted&&!opens&&unc_stats_buffer(0,"f","fn",1,0,1)==game_block&&unc_can_stat(0)==0&&unc_write_stats(0)==7);
 assert(game_buffer_calls==1&&game_can_calls==1&&game_write_calls==1&&!strcmp(unc_profile_status(),"state=idle file=none v=0 user=00000000 saves=0 failed=0 rc=0 reads=0 gate=0 withheld=0"));

 /* ---- UNC ONLINE opened (Cemu: the content folder can be written): a new profile, made as the game makes one, and saved at once ---- */
 strcpy(home_text,"1");tick(1000);
 assert(mounted&&owner==0&&file_state==FILE_NEW&&writable&&version==239&&!zombies&&!strcmp(profile_dvar,"earned"));
 assert(!strcmp(commands,"exec mp/stats_init.cfg;")&&version_sets==1&&sets[0][100]==10&&sets[0][0]==239&&sets[0][5]==(U8)(5*7+3));
 assert(sets[0][F_FETCHED]==1&&sets[0][F_NOUPLOAD]==1&&sets[0][F_DDL]==1&&sets[0][F_CHECKSUM]==0&&sets[2][F_FETCHED]==1&&sets[2][F_NOUPLOAD]==1);
 assert(!saves&&!find(CONTENT));
 tick(1000);
 assert(saves==1&&file_state==FILE_LOADED&&holds(CONTENT,sets[0])&&!find(CONTENT ".tmp")&&!find(CONTENT ".bak")&&!find(CARD));
 {File*f=find(CONTENT);assert(get32(f->data+4)==1&&f->data[8]=='m'&&get32(f->data+12)==239&&get32(f->data+16)==STATS&&get32(f->data+20)==crc32(sets[0],STATS));for(int i=24;i<HEAD;++i)assert(!f->data[i]);}
 /* the hooks while mounted */
 game_buffer_calls=game_can_calls=game_write_calls=0;
 assert(unc_stats_buffer(0,"f","fn",1,0,1)==sets[0]&&unc_stats_buffer(0,"f","fn",1,1,0)==sets[0]&&unc_stats_buffer(0,"f","fn",1,2,0)==sets[1]&&unc_stats_buffer(0,"f","fn",1,3,0)==sets[2]);
 assert(!game_buffer_calls&&unc_stats_buffer(0,"f","fn",1,4,0)==game_block&&unc_stats_buffer(1,"f","fn",1,0,0)==game_block&&unc_stats_buffer(0,"f","fn",1,-1,0)==game_block&&game_buffer_calls==3);
 assert(unc_can_stat(0)==1&&!game_can_calls&&unc_can_stat(1)==0&&game_can_calls==1);
 assert(unc_write_stats(0)==0&&!game_write_calls&&withheld==1&&unc_write_stats(2)==7&&game_write_calls==1);
 /* nothing changed: no more saves */
 for(int i=0;i<10;++i)tick(1000);
 assert(saves==1&&writes==1);
 /* a change is saved within a second or so; the file it replaces becomes the backup */
 {U8 before[STATS];memcpy(before,sets[0],STATS);
  sets[0][2000]^=0x55;tick(200);assert(saves==1);tick(1000);
  assert(saves==2&&holds(CONTENT,sets[0])&&holds(CONTENT ".bak",before)&&!find(CONTENT ".tmp"));
  /* during a match nothing is written; after it, once */
  set_match(1);sets[0][2001]^=1;for(int i=0;i<30;++i)tick(1000);assert(saves==2&&writes==2);
  set_match(0);tick(1000);assert(saves==3&&holds(CONTENT,sets[0]));}
 /* an online session (PROTARIUM NETWORK): the hooks are the game's at once, before any frame */
 session_modes=2|4;game_buffer_calls=game_can_calls=game_write_calls=0;
 assert(mounted&&unc_stats_buffer(0,"f","fn",1,0,1)==game_block&&unc_can_stat(0)==0&&unc_write_stats(0)==7&&game_buffer_calls==1&&game_can_calls==1&&game_write_calls==1);
 sets[0][2002]^=1;tick(16);
 assert(!mounted&&saves==4&&holds(CONTENT,sets[0])&&!strcmp(profile_dvar,"")&&owner==-1);       /* unmounted in the next frame, saved first */
 session_modes=2;strcpy(home_text,"0");tick(5000);assert(!mounted);
 /* Back out of UNC ONLINE with nothing else going on: unmounted; a join or hosting keeps it mounted */
 strcpy(home_text,"1");tick(1000);assert(mounted&&saves==4&&!strcmp(commands,"exec mp/stats_init.cfg;"));   /* read once in a boot: no reload, no second init */
 strcpy(home_text,"0");active=1;tick(1000);assert(mounted);active=0;hosting=1;tick(1000);assert(mounted);
 set_match(1);hosting=0;tick(1000);assert(mounted);                                   /* never unmounted inside a match */
 set_match(0);tick(1000);assert(!mounted);
 /* another thread's frame does nothing */
 strcpy(home_text,"1");main_thread=0;tick(2000);assert(!mounted);main_thread=1;

 /* ---- the next boot reads the file ---- */
 {U8 kept[STATS];memcpy(kept,sets[0],STATS);
  boot();strcpy(home_text,"1");tick(1000);
  assert(mounted&&file_state==FILE_LOADED&&!memcmp(sets[0],kept,STATS)&&!memcmp(sets[2],kept,STATS)&&!commands[0]&&!version_sets);
  for(int i=0;i<5;++i)tick(1000);
  assert(!writes&&!saves&&!strcmp(unc_profile_status(),"state=mounted file=loaded v=239 user=80000001 saves=0 failed=0 rc=0 reads=0 gate=0 withheld=0"));
  /* the controller of the primary local client owns the profile */
  boot();primary=1;controller_of_primary=2;strcpy(home_text,"1");tick(1000);
  assert(mounted&&owner==2&&unc_stats_buffer(2,"f","fn",1,0,0)==sets[0]&&unc_stats_buffer(0,"f","fn",1,0,0)==game_block);
  primary=0;controller_of_primary=0;

  /* ---- a file that is there and is not a valid profile is left alone, and nothing is saved ---- */
  static const struct{int at;const char*what;}bad[]={{HEAD+77,"a changed stats byte"},{0,"the magic"},{7,"the format"},{8,"the mode"},{15,"the version"},{19,"the size"},{HEAD,"the stats definition's version in the stats"}};
  for(unsigned k=0;k<sizeof bad/sizeof*bad;++k){
   wipe();boot();strcpy(dirs[0],"/vol/content/unbound");strcpy(dirs[1],"/vol/content/unbound/profiles");strcpy(dirs[2],"/vol/content/unbound/profiles/80000001");
   File*f=create(CONTENT);put32(f->data+4,1);memcpy(f->data,"UNCP",4);f->data[8]='m';put32(f->data+12,239);put32(f->data+16,STATS);
   memcpy(f->data+HEAD,kept,STATS);put32(f->data+20,crc32(kept,STATS));f->size=TOTAL;
   U8 original[TOTAL];f->data[bad[k].at]^=0x40;if(bad[k].at==HEAD)put32(f->data+20,crc32(f->data+HEAD,STATS));memcpy(original,f->data,TOTAL);
   strcpy(home_text,"1");tick(1000);
   assert(mounted&&file_state==FILE_DAMAGED&&!writable&&sets[0][5]==(U8)(5*7+3)&&!strcmp(commands,"exec mp/stats_init.cfg;"));
   sets[0][300]^=9;for(int i=0;i<40;++i)tick(1000);strcpy(home_text,"0");tick(1000);
   assert(!mounted&&!writes&&!renames&&f->used&&f->size==TOTAL&&!memcmp(f->data,original,TOTAL)&&!find(CONTENT ".tmp")&&!find(CONTENT ".bak"));
   assert(strstr(unc_profile_status(),"file=damaged,readonly"));
  }
  /* too long, too short */
  for(int delta=-1;delta<=1;delta+=2){
   wipe();boot();strcpy(dirs[0],"/vol/content/unbound");strcpy(dirs[1],"/vol/content/unbound/profiles");strcpy(dirs[2],"/vol/content/unbound/profiles/80000001");
   File*f=create(CONTENT);memcpy(f->data,"UNCP",4);put32(f->data+4,1);f->data[8]='m';put32(f->data+12,239);put32(f->data+16,STATS);memcpy(f->data+HEAD,kept,STATS);put32(f->data+20,crc32(kept,STATS));f->size=TOTAL+delta;
   strcpy(home_text,"1");tick(1000);sets[0][9]^=1;tick(2000);
   assert(file_state==FILE_DAMAGED&&!writes&&f->size==TOTAL+delta);
  }
  /* the file is missing and its backup is whole (a save stopped before its last step): the backup is the profile, and the file is written again at once */
  wipe();boot();strcpy(dirs[0],"/vol/content/unbound");strcpy(dirs[1],"/vol/content/unbound/profiles");strcpy(dirs[2],"/vol/content/unbound/profiles/80000001");
  {File*f=create(CONTENT ".bak");memcpy(f->data,"UNCP",4);put32(f->data+4,1);f->data[8]='m';put32(f->data+12,239);put32(f->data+16,STATS);memcpy(f->data+HEAD,kept,STATS);put32(f->data+20,crc32(kept,STATS));f->size=TOTAL;}
  strcpy(home_text,"1");tick(1000);
  assert(mounted&&file_state==FILE_BACKUP&&writable&&!memcmp(sets[0],kept,STATS)&&!commands[0]);
  tick(1000);assert(saves==1&&file_state==FILE_LOADED&&holds(CONTENT,kept));
 }

 /* ---- a console: its content cannot be written, so the profile is on the card ---- */
 wipe();boot();cemu=0;strcpy(home_text,"1");tick(1000);tick(1000);
 assert(mounted&&saves==1&&holds(CARD,sets[0])&&!find(CONTENT)&&is_dir("/vol/external01/unbound/profiles/80000001")&&!is_dir("/vol/content/unbound"));
 {U8 kept[STATS];sets[0][4000]=0x5a;tick(1000);assert(saves==2);memcpy(kept,sets[0],STATS);
  boot();strcpy(home_text,"1");tick(1000);assert(file_state==FILE_LOADED&&!memcmp(sets[0],kept,STATS));
  /* a write that comes up short: the file and its backup stay as they were; the next try waits, then succeeds */
  U8 on_card[TOTAL];memcpy(on_card,find(CARD)->data,TOTAL);
  sets[0][4001]=1;fail_write=1;tick(1000);
  assert(saves==0&&failures==1&&last_rc<0&&!memcmp(find(CARD)->data,on_card,TOTAL)&&find(CARD ".tmp")&&find(CARD ".tmp")->size==TOTAL/2);
  for(int i=0;i<14;++i)tick(1000);assert(failures==1&&writes==1);
  tick(1500);assert(saves==1&&failures==1&&holds(CARD,sets[0])&&!find(CARD ".tmp"));
  /* the last step fails: the backup holds the profile from before, and the next boot takes it */
  memcpy(kept,sets[0],STATS);sets[0][4002]=2;fail_rename_to_file=1;tick(1000);
  assert(failures==2&&!find(CARD)&&holds(CARD ".bak",kept)&&find(CARD ".tmp"));
  boot();strcpy(home_text,"1");tick(1000);assert(file_state==FILE_BACKUP&&writable&&!memcmp(sets[0],kept,STATS));
  tick(1000);assert(saves==1&&holds(CARD,kept));
 }
 /* no card: the session runs on a new profile; every save fails and is tried again no more often than every 15 seconds */
 wipe();boot();card=0;strcpy(home_text,"1");tick(1000);
 assert(mounted&&file_state==FILE_NEW&&unc_stats_buffer(0,"f","fn",1,0,0)==sets[0]);
 for(int i=0;i<31;++i)tick(1000);
 assert(!saves&&failures==3&&!writes&&strstr(unc_profile_status(),"state=mounted file=new v=239 user=80000001 saves=0 failed=3 rc=-"));
 card=1;
 /* the system's file calls cannot be found: mounted, nothing written, nothing tried */
 wipe();boot();fs_exports=0;strcpy(home_text,"1");tick(1000);sets[0][1]^=1;for(int i=0;i<40;++i)tick(1000);
 assert(mounted&&!writable&&!opens&&!adds&&strstr(unc_profile_status(),"file=new,readonly"));
 fs_exports=1;
 /* the game has not loaded its stats definition yet: not mounted until it has */
 wipe();boot();cemu=1;native_stats_ddl=0;strcpy(home_text,"1");for(int i=0;i<5;++i)tick(1000);
 assert(!mounted&&!loaded&&unc_stats_buffer(0,"f","fn",1,0,0)==game_block);
 native_stats_ddl=&definition_object;tick(1000);assert(mounted);
 /* no user id to be had: the folder is 00000000 */
 wipe();boot();act_ok=0;strcpy(home_text,"1");tick(1000);tick(1000);
 assert(saves==1&&find("/vol/content/unbound/profiles/00000000/mp-earned-v239.ddl"));act_ok=1;

 /* ---- Zombies: its own file, its own stats version, its own init ---- */
 wipe();boot();session_modes=2|16;definition_version=50;strcpy(home_text,"1");tick(1000);tick(1000);
 assert(mounted&&zombies&&version==50&&!strcmp(commands,"exec zm/stats_init.cfg;")&&saves==1&&find("/vol/content/unbound/profiles/80000001/zm-earned-v50.ddl")&&
        find("/vol/content/unbound/profiles/80000001/zm-earned-v50.ddl")->data[8]=='z');
  /* UI2. Cold sandbox, parked, corrupt, wrong version, fetched and unfetched native.
    Neither display path may create a set or alter the mounted profile. */
 {
  int before=writes;
  assert(zr_earned()==sets[0]&&!zr_stock());
  zr_stock_set[0]=50;zr_stock_set[F_DDL]=1;zr_stock_set[F_FETCHED]=1;
  assert(!zr_stock());zr_fetched=1;assert(zr_stock()==zr_stock_set);
  zr_stock_set[F_DDL]=0;assert(!zr_stock());zr_stock_set[F_DDL]=1;
  zr_stock_set[0]=239;assert(!zr_stock());zr_stock_set[0]=50;
  session_modes|=4;assert(!zr_stock()&&!zr_earned());session_modes&=~4u;
  set_match(1);assert(!zr_stock()&&!zr_earned());set_match(0);
  zr_fetched=0;
  slot=UNLOCK_ALL;other.loaded=1;assert(zr_earned()==parked);
  other.loaded=0;
  const U8*old=zr_earned();assert(old&&old!=sets[0]&&old!=parked&&!memcmp(old,sets[0],STATS));
  File*zfile=find("/vol/content/unbound/profiles/80000001/zm-earned-v50.ddl");
  zfile->data[9]=1;assert(!zr_earned());zfile->data[9]=0;
  zfile->data[HEAD+99]^=1;assert(!zr_earned());zfile->data[HEAD+99]^=1;
  assert(writes==before&&slot==UNLOCK_ALL&&!other.loaded);slot=EARNED;
  puts("PASS: UI2 Zombies history, cold sandbox, parked, fetched-only stock fallback and read-only checks");
 }

 /* a Multiplayer file is not a Zombies profile, whatever it is called */
 {File*f=find("/vol/content/unbound/profiles/80000001/zm-earned-v50.ddl");f->data[8]='m';boot();session_modes=2|16;strcpy(home_text,"1");tick(1000);assert(file_state==FILE_DAMAGED&&!writable);}
 definition_version=239;

 /* ---- F121: the unlock-all profile, the preference, the stats reset, "were stats fetched?" ---- */
#define SANDBOX "/vol/content/unbound/profiles/80000001/mp-unlock-all-v239.ddl"
#define PREF "/vol/content/unbound/profiles/80000001/mp-preferences-v1.ddl"
 wipe();boot();session_modes=2;strcpy(home_text,"1");tick(1000);tick(1000);
 assert(mounted&&slot==EARNED&&!strcmp(unlock_text,"0")&&!strcmp(profile_dvar,"earned")&&saves==1&&unc_profile_slot()==0&&!find(PREF));
 sets[0][3000]=0x11;tick(1000);                                                        /* something earned, and saved */
 {U8 earned_stats[STATS],sandbox_stats[STATS];memcpy(earned_stats,sets[0],STATS);
  strcpy(unlock_text,"1");tick(1000);                                                  /* the menu turns Unlock All on */
  assert(slot==UNLOCK_ALL&&unc_profile_slot()==1&&!strcmp(profile_dvar,"unlockall")&&find(PREF)&&find(PREF)->size==1&&find(PREF)->data[0]==2);
  /* a new sandbox profile, made as a new player's; the earned one was saved first and its file is untouched */
  assert(sets[0][3000]!=0x11&&sets[0][5]==(U8)(5*7+3)&&holds(CONTENT,earned_stats)&&!strcmp(commands,"exec mp/stats_init.cfg;exec mp/stats_init.cfg;"));
  tick(1000);assert(holds(SANDBOX,sets[0])&&find(SANDBOX)->data[9]==1&&find(CONTENT)->data[9]==0);
  sets[0][3001]=0x22;tick(1000);memcpy(sandbox_stats,sets[0],STATS);
  /* Visiting either host leaves our preference and earned rank intact. */
  assert(unc_profile_earned()==parked&&!memcmp(unc_profile_earned(),earned_stats,STATS));
  strcpy(unlock_text,"0");active=1;policy=1;tick(1000);assert(slot==UNLOCK_ALL&&find(PREF)->data[0]==1);
  policy=0;tick(16);assert(slot==EARNED&&!unc_local_unlock()&&unc_profile_earned()==sets[0]);
  set_match(1);policy=1;int before=writes;unc_profile_follow_policy();
  assert(slot==UNLOCK_ALL&&writes==before&&!memcmp(unc_profile_earned(),earned_stats,STATS));
  policy=0;tick(16);assert(slot==EARNED&&writes==before);
  set_match(0);active=0;hosting=1;policy=1;tick(16);assert(slot==UNLOCK_ALL);
  policy=-1;hosting=0;tick(16);
  assert(slot==EARNED&&!memcmp(sets[0],earned_stats,STATS)&&!memcmp(sets[2],earned_stats,STATS)&&holds(SANDBOX,sandbox_stats)&&!strcmp(profile_dvar,"earned"));
  strcpy(unlock_text,"1");tick(1000);
  assert(slot==UNLOCK_ALL&&!memcmp(sets[0],sandbox_stats,STATS)&&!strcmp(commands,"exec mp/stats_init.cfg;exec mp/stats_init.cfg;"));   /* from memory: nothing made new */
  /* the next boot starts on the preferred profile, read from its own file */
  boot();strcpy(home_text,"1");tick(1000);
  assert(mounted&&slot==UNLOCK_ALL&&!strcmp(unlock_text,"1")&&!memcmp(sets[0],sandbox_stats,STATS)&&file_state==FILE_LOADED&&!commands[0]);
  assert(unc_local_unlock()&&!memcmp(unc_profile_earned(),earned_stats,STATS));
  policy=0;tick(16);assert(slot==EARNED&&!strcmp(unlock_text,"1")&&find(PREF)->data[0]==2);
  policy=-1;tick(16);assert(slot==UNLOCK_ALL);
  strcpy(unlock_text,"x");tick(1000);assert(!strcmp(unlock_text,"1")&&slot==UNLOCK_ALL);        /* not 0 or 1: put back */
  /* an earned file under the sandbox's name is not the sandbox profile: it is left alone, the backup is taken, and nothing is saved over it */
  {File*f=find(SANDBOX);f->data[9]=0;boot();strcpy(home_text,"1");tick(1000);assert(slot==UNLOCK_ALL&&file_state==FILE_BACKUP&&!writable&&find(SANDBOX)->data[9]==0);f->data[9]=1;}
  boot();strcpy(home_text,"1");tick(1000);assert(file_state==FILE_LOADED);
  /* the game's stats reset, with the profile mounted, makes UNC's profile new and does not reach the game's routine */
  commands[0]=0;sets[0][3001]=0x22;
  unc_reset_stats(0,1,3);
  assert(!game_reset_calls&&sets[0][3001]!=0x22&&sets[0][5]==(U8)(5*7+3)&&!strcmp(commands,"exec mp/stats_init.cfg;")&&sets[2][5]==sets[0][5]&&sets[0][F_FETCHED]==1);
  unc_reset_stats(1,1,3);session_modes=2|4;unc_reset_stats(0,1,3);session_modes=2;
  assert(game_reset_calls==2);
  /* "were stats fetched?": yes for the mounted profile's controller and sets; the game's answer for everything else */
  assert(unc_have_all_stats(0)==1&&unc_have_stats(0,0)==1&&unc_have_stats(0,3)==1&&!game_have_calls);
  assert(unc_have_all_stats(1)==0&&unc_have_stats(0,4)==0&&unc_have_stats(2,0)==0&&game_have_calls==3);
  session_modes=2|4;assert(unc_have_all_stats(0)==0&&unc_profile_slot()==-1&&!unc_profile_stats(0)&&unc_profile_owner()==0);session_modes=2;
  assert(strstr(unc_profile_slot_status(),"profile=unlockall pref=1 switches=1 resets=1"));
 }
 puts("PASS: UNC's saved profiles (F119, F121): two profiles and a saved preference, the stats reset kept to UNC's profile; the three routines are the game's unless the profile is mounted and the session is not online; a new profile, a saved one, its backup, a damaged file left alone; content on Cemu, the card on a console; never saved during a match");
 /* ---- F124: class sets of their own ---- */
 #define CLASSES_OLD "/vol/content/unbound/profiles/80000001/mp-earned-systemlink-classes-v48.ddl"
 #define CLASSES_EARNED "/vol/content/unbound/profiles/80000001/mp-earned-systemlink-classes-v48-r2.ddl"
 #define CLASSES_SANDBOX "/vol/content/unbound/profiles/80000001/mp-unlock-all-systemlink-classes-v48-r2.ddl"
 {U32 low=(U32)(__UINTPTR_TYPE__)&cac_state;
  wipe();boot();exe_size=848;
  for(int c=0;c<4;++c){memset(game_exe[c],0x10+c,sizeof game_exe[c]);game_exe[c][0]=48;game_exe[c][1]=0;}
  /* not mounted: both routines are the game's */
  assert(unc_exe_buffer(0)==game_exe[0]&&(U32)(unc_cac_root(0)>>32)==(U32)(__UINTPTR_TYPE__)game_exe[0]&&(U32)unc_cac_root(0)==low&&!class_reads);
  strcpy(home_text,"1");tick(1000);
  /* Mounted on private buffers initialized with the native custom defaults. */
  U8*mine=unc_exe_buffer(0);
  assert(mounted&&mine!=game_exe[0]&&mine==classes[0]&&mine[500]==0x6b&&game_exe[0][500]==0x10&&seeds==1&&sets[0][45000]==0x6c&&sets[2][45000]==0x6c);
  assert(class_set[0].file_state==FILE_NEW&&class_set[0].version==48&&class_set[0].bytes==848);
  assert((U32)(unc_cac_root(0)>>32)==(U32)(__UINTPTR_TYPE__)mine&&(U32)unc_cac_root(0)==low&&class_reads==2&&unc_exe_buffer(1)==game_exe[1]&&(U32)(unc_cac_root(1)>>32)==(U32)(__UINTPTR_TYPE__)game_exe[1]);
  tick(1000);assert(class_saves==1&&find(CLASSES_EARNED)&&find(CLASSES_EARNED)->size==HEAD+848&&!memcmp(find(CLASSES_EARNED)->data,"UNCC",4)&&!memcmp(find(CLASSES_EARNED)->data+HEAD,mine,848));
  assert(!find(CLASSES_EARNED ".tmp")&&find(CLASSES_EARNED)->data[8]=='m'&&find(CLASSES_EARNED)->data[9]==0&&get32(find(CLASSES_EARNED)->data+12)==48&&get32(find(CLASSES_EARNED)->data+16)==848);
  /* an edit in the class editor lands in UNC's set and is saved; the game's own buffer is never written */
  mine[300]=0x77;tick(1000);assert(class_saves==2&&find(CLASSES_EARNED)->data[HEAD+300]==0x77&&game_exe[0][300]==0x10&&find(CLASSES_EARNED ".bak"));
  set_match(1);mine[301]=0x78;tick(1000);tick(1000);assert(class_saves==2);set_match(0);tick(1000);assert(class_saves==3);      /* never during a match */
  /* the unlock-all profile has a set of its own, which also starts from the game's buffer, not from the earned set */
  strcpy(unlock_text,"1");tick(1000);
  U8*sandbox=unc_exe_buffer(0);
  assert(slot==UNLOCK_ALL&&sandbox==classes[1]&&sandbox[300]==0x10&&class_set[1].loaded);
  sandbox[300]=0x55;tick(1000);assert(find(CLASSES_SANDBOX)&&find(CLASSES_SANDBOX)->data[HEAD+300]==0x55&&find(CLASSES_SANDBOX)->data[9]==1&&find(CLASSES_EARNED)->data[HEAD+300]==0x77);
  strcpy(unlock_text,"0");tick(1000);assert(slot==EARNED&&unc_exe_buffer(0)==classes[0]&&classes[0][300]==0x77&&classes[0][301]==0x78);
  /* an online session: the game's own again, at once; back when it is over */
  session_modes=2|4;assert(unc_exe_buffer(0)==game_exe[0]&&(U32)(unc_cac_root(0)>>32)==(U32)(__UINTPTR_TYPE__)game_exe[0]);session_modes=2;
  /* the next boot loads both sets from their files; the game's buffer, changed meanwhile, does not come into it */
  boot();game_exe[0][300]=0x99;strcpy(home_text,"1");tick(1000);
  assert(class_set[0].file_state==FILE_LOADED&&classes[0][300]==0x77&&classes[0][301]==0x78&&!class_saves);
  tick(1000);assert(!class_saves&&!seeds);
  strcpy(unlock_text,"1");tick(1000);assert(classes[1][300]==0x55&&class_set[1].file_state==FILE_LOADED);strcpy(unlock_text,"0");tick(1000);
  /* a damaged file is left as it is and nothing is saved over it; its backup is taken read-only */
  {File*f=find(CLASSES_EARNED);f->data[HEAD+5]^=1;boot();strcpy(home_text,"1");tick(1000);
   assert(class_set[0].file_state==FILE_BACKUP&&!class_set[0].writable&&classes[0][300]==0x77);classes[0][400]=1;tick(1000);tick(1000);assert(!class_saves);f->data[HEAD+5]^=1;}
  /* a file of another settings version is not this game's: a new set from the game's buffer, and that file stays */
  {boot();for(int c=0;c<4;++c)game_exe[c][0]=49;strcpy(home_text,"1");tick(1000);tick(1000);
   assert(class_set[0].version==49&&class_set[0].file_state==FILE_LOADED&&classes[0][300]==0x99&&find(CLASSES_EARNED)&&find("/vol/content/unbound/profiles/80000001/mp-earned-systemlink-classes-v49-r2.ddl"));
   for(int c=0;c<4;++c)game_exe[c][0]=48;}
  /* Zombies has no class sets; a settings size the game has not set yet leaves the game's classes in use until it has */
  boot();session_modes=2|16;strcpy(home_text,"1");tick(1000);assert(mounted&&zombies&&unc_exe_buffer(0)==game_exe[0]);
  boot();exe_size=0;strcpy(home_text,"1");tick(1000);assert(mounted&&unc_exe_buffer(0)==game_exe[0]);exe_size=848;tick(1000);assert(unc_exe_buffer(0)==classes[0]);
  assert(strstr(unc_classes_status(),"loaded v=48 bytes=848 saves=0 failed=0 rc=0 reads="));
  /* Locked earned classes get one reset per boot or Prestige, and pre-r2 files remain in place. */
  boot();cac_lock=5;strcpy(home_text,"1");tick(1000);tick(1000);assert(seeds==1);
  classes[0][500]=8;unc_reset_locked_classes();assert(seeds==2&&classes[0][500]==0x6b);
  wipe();boot();no_table=1;strcpy(home_text,"1");tick(1000);tick(1000);
  assert(!class_saves&&!class_set[0].checked&&classes[0][500]==0x10&&sets[0][45000]!=0x6c);
  File*old=create(CLASSES_OLD);old->data[0]=0x77;old->size=1;
  boot();strcpy(home_text,"1");tick(1000);tick(1000);
  assert(seeds==1&&class_saves==1&&find(CLASSES_EARNED)&&find(CLASSES_OLD)==old&&old->data[0]==0x77);
  exe_size=0;}
 puts("PASS: class sets of their own (F124): the two routines that hand out the game's System Link classes give the mounted profile's own set, saved and loaded like the stats; the game's buffer is never written; one set for each profile; none in Zombies");
 /* ---- F125: achievements ---- */
 #define ACH "/vol/content/unbound/profiles/80000001/achievements-v1/"
 {wipe();boot();
  assert(unc_achievement("MP_MISC_1",0)==0&&ach_refused==1);                                   /* nothing mounted */
  strcpy(home_text,"1");tick(1000);assert(mounted&&!strcmp(ach_dvar,"00000"));
  set_match(1);messages[0]=0;
  assert(unc_achievement("MP_MISC_4",0)==1&&find(ACH "MP_MISC_4")&&find(ACH "MP_MISC_4")->size==0&&!strcmp(ach_dvar,"00010")&&!strcmp(messages,"0:Achievement unlocked: Trained Up;"));
  messages[0]=0;assert(unc_achievement("MP_MISC_4",0)==0&&!messages[0]&&ach_known==1);         /* once */
  assert(unc_achievement("ZM_DONT_FIRE",0)==1&&find(ACH "ZM_DONT_FIRE")&&!strcmp(messages,"0:Achievement unlocked: ZM_DONT_FIRE;"));
  messages[0]=0;set_match(0);assert(unc_achievement("MP_MISC_1",0)==1&&!messages[0]&&!strcmp(ach_dvar,"10010"));   /* outside a match: recorded, nothing said */
  {U32 r=ach_refused;static const char*const bad[]={"","MP_","mp_misc_1","XX_THING","MP_MISC 1","ZM_../X","ZM_ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_TOO_LONG"};
   for(unsigned i=0;i<sizeof bad/sizeof*bad;++i)assert(unc_achievement(bad[i],0)==0);assert(ach_refused==r+7&&!unc_achievement(0,0));}
  session_modes=2|4;assert(unc_achievement("MP_MISC_5",0)==0);session_modes=2;                 /* not in an online session */
  strcpy(unlock_text,"1");tick(1000);assert(slot==UNLOCK_ALL&&unc_achievement("MP_MISC_5",0)==0&&unc_achievement("ZM_OTHER",0)==1);strcpy(unlock_text,"0");tick(1000);   /* the Multiplayer five need the earned profile */
  /* the next boot reads the five markers when the profile is mounted, and an old marker is never announced again */
  boot();ach_dvar[0]=0;strcpy(home_text,"1");tick(1000);assert(!strcmp(ach_dvar,"10010"));
  set_match(1);messages[0]=0;assert(unc_achievement("ZM_DONT_FIRE",0)==0&&unc_achievement("MP_MISC_1",0)==0&&!messages[0]);set_match(0);
  assert(strstr(unc_achievement_status()," mp=10010"));}
 puts("PASS: achievements (F125): a marker file made once for an id, said in the match the first time only, the five Multiplayer ones published for the Barracks and kept off the unlock-all profile, ids checked, nothing in an online session");
 /* F126: whose sessions are UNC's */
 session_modes=2;active=0;assert(unc_link_session());session_modes=2|4;assert(!unc_link_session());session_modes=1;assert(!unc_link_session());
 session_modes=8;assert(!unc_link_session());active=1;assert(unc_link_session());session_modes=8|16;assert(unc_link_session());session_modes=8|4;assert(!unc_link_session());
 session_modes=2|8;active=0;assert(unc_link_session());session_modes=2;
 puts("PASS: unc_link_session (F126): a System Link session that is not online, or a UNC match joined directly");
 /* F133: a small note of the console user's, one file for both modes; read back as written; none, too long for the reader, or off
    the main thread says so */
 {char text[20];
  #define NOTE "/vol/content/unbound/profiles/80000001/motd-ack-v1.txt"
  assert(unc_profile_note_read("motd-ack-v1.txt",text,sizeof(text))==0&&!find(NOTE));
  assert(unc_profile_note_write("motd-ack-v1.txt","42",2)==0&&find(NOTE)&&find(NOTE)->size==2);
  assert(unc_profile_note_read("motd-ack-v1.txt",text,sizeof(text))==2&&!strcmp(text,"42"));
  assert(unc_profile_note_write("motd-ack-v1.txt","1234567890123456",16)==0&&unc_profile_note_read("motd-ack-v1.txt",text,sizeof(text))==16&&!strcmp(text,"1234567890123456"));
  assert(unc_profile_note_read("motd-ack-v1.txt",text,8)==0&&unc_profile_note_write("motd-ack-v1.txt","",0)==-2);
  main_thread=0;assert(unc_profile_note_read("motd-ack-v1.txt",text,sizeof(text))==-2&&unc_profile_note_write("motd-ack-v1.txt","43",2)==-2);main_thread=1;
  assert(find(NOTE)->size==16);}
 puts("PASS: a note of the console user's (F133): a small file beside the profiles, shared by both modes");
 return 0;
}
