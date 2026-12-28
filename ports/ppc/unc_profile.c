/* UNC's own saved profiles, kept apart from the game's online stats (F119; two profiles and the stats reset since
   F121). Steps 1 and 3 of UNC_PROGRESSION_PORT_SCOPE_20261129/SCOPE.md. The user, 2026-11-29: "build it so it saves
   to the sd card in unbound".

   The rule this file exists for: UNC does not break Protarium. The game keeps each controller's online stats in a
   block of its own (0x11abda40), fetches them from the online service and uploads them to it. UNC never writes that
   block and never uploads anything. It has a block of its own here, and these of the game's routines come through
   this file:

   - unc_stats_buffer    entry hook on LiveStorage_GetStatsBufferWithCaller(controller, file, function, line, location,
                         verify): the one routine through which every reader and writer of stats outside the storage
                         code gets its buffer. Mounted: UNC's set for that location. The game's storage code (fetch,
                         upload, backup) reaches the game's block through its own static lookup, which is left alone.
   - unc_can_stat        entry hook on LiveStats_CanPerformStatOperation(controller). Mounted: yes.
   - unc_write_stats     entry hook on LiveStorage_WritePlayerStats(controller), the upload. Mounted: nothing is uploaded.
   - unc_reset_stats     (F121) entry hook on LiveStats_ResetStats(controller, flag, reason). The game's reset reaches the
                         stats through the storage code's static lookup and marks them for upload, so with the profile
                         mounted it would wipe the GAME's block. Mounted: UNC's profile is made new instead.
   - unc_have_all_stats, unc_have_stats   (F121) stand at chosen calls of LiveStorage_DoWeHaveAllStats(controller) and
                         LiveStorage_DoWeHaveStats(controller, location), in readers that give up when the online
                         service's stats were never fetched (the item lock test, the rank and Prestige readers, the menu
                         scripts' stats, the party list's rank). Mounted: yes. The storage code's own uses of the two
                         routines (what to fetch, what to upload) are not touched.

   Mounted means: the session is not an online one (the game's Online bit, which PROTARIUM NETWORK sets, turns every
   routine above back into the game's own at once), UNC is in use (UNC ONLINE is open or was left for a lobby or a
   match: ub_unc_home; a UNC join or match is in progress; or this console hosts), and the controller is the primary
   local player's.

   Two profiles (F121), as on Windows: "earned" (ranks, XP and unlocks as played for) and "unlock-all" (a sandbox:
   everything open, nothing earned, its own stats). The dvar ub_unc_unlock_all (0 or 1) holds the saved local
   preference. F148 follows the MP host separately, so a guest's preference survives a visit to either lobby.

   The files: <root>/unbound/profiles/<user>/<mp|zm>-<earned|unlock-all>-v<version>.ddl and
   <mp|zm>-preferences-v1.ddl, where <root> is the game's content folder on Cemu and the SD card on a console (content
   first, as the settings file and the support log do; a console cannot write its content), <user> is the console
   user's persistent id in hex, and <version> is the version of the stats definition the running game loaded (239 in
   Multiplayer, 50 in Zombies; a Windows file has another version and another layout and is never read). A profile is
   64 bytes of header (magic, format, mode, profile, version, size, CRC-32 of the stats), then the 0xc400 bytes of
   stats. A save writes <file>.tmp, reads it back, moves the old file to <file>.bak and the new one into place; a load
   that finds no valid file takes a valid .bak. A file that is there but not valid is left exactly as it is: the
   session runs on a new profile and saves nothing. The preference is one byte: 1 off, 2 on.

   Each file is read once in a boot. A profile is saved when its stats changed, at most once a second, never during a
   match, and before it is unmounted or swapped out. All of it on the main thread.

   Class sets of their own (F124). The game keeps a controller's System Link classes in its settings buffer
   (0x10d6d988 + controller * 0x7d3, the first GamerProfile_GetExeSettingsSize() bytes; saved to the game's own save).
   Two routines hand it out, and both come through here:
   - unc_cac_root      entry hook on GamerProfile_GetCACRoot(controller), which answers with two words (the buffer, the
                       class root's state). Its only callers are BG_UnlockablesGetLocalCACRoot, which every class reader
                       and editor uses, and the "equip default class" command.
   - unc_exe_buffer    entry hook on GamerProfile_GetExeSettingsBuffer(controller). Its only caller in the game builds
                       the stats a System Link player sends its host; stats.c asks it for the classes sent to a PC host.
   Mounted, in Multiplayer, for the owning controller: the mounted profile's own class set. A set starts as a copy of
   the game's buffer of that moment (the player's System Link classes as they are) and from then on is UNC's alone:
   the game's buffer is never written through these two again. F148 initializes the copied classes from native defaults.
   The file is mp-<earned|unlock-all>-systemlink-classes-v<version>-r2.ddl,
   where <version> is the version in the buffer's own header: 64 bytes of header (UNCC, format, mode, profile, version,
   size, CRC-32), then the buffer. Saved and loaded by the same rules as the stats. No class sets in Zombies. */
#include "endpoint.h"
extern int Sys_IsMainThread(void),host_enabled(void),client_controller(int),primary_client(void),Dvar_GetInt(const void*);
extern void*Dvar_FindVar(const char*);extern const char*mm_dvar_text(const void*);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern U32 Sys_Milliseconds(void);
extern int OSDynLoad_Acquire(const char*,U32*),OSDynLoad_FindExport(U32,int,const char*,void*),pc_core_export(const char*,void*);
extern void*memcpy(void*,const void*,__SIZE_TYPE__),*memset(void*,int,__SIZE_TYPE__);
extern volatile U32 active,session_modes;
extern int unc_effective_unlock(void),unc_class_editor_lock(void),unc_seed_classes(int,U8*,U8*);
extern volatile U8 client_ui[];
extern U8*saved_stats_buffer(int,const char*,const char*,int,int,int);
extern int saved_can_stat(int),saved_write_stats(int);
extern void saved_reset_stats(int,int,int);
/* F124: the game's two ways to a controller's settings buffer, which holds its System Link classes, and that buffer's size */
extern unsigned long long saved_cac_root(int);extern U8*saved_exe_buffer(int);extern int gamer_exe_size(void);
/* the game's: DDL_ResetAndAssociateBuffer(buffer, bytes, definition), DDL_GetHeaderVersion(buffer),
   Cmd_ExecuteSingleCommand(local client, controller, text, from remote), LiveStats_SetIntPlayerStatInternal(controller,
   path length, path, buffer, value); the word holding the loaded stats definition; the word holding the dvar whose
   value the game writes to PlayerStatsList.STATS_VERSION in a new player's stats; the two "were stats fetched?" tests. */
extern void native_ddl_reset(U8*,int,void*),native_command(int,int,const char*,int),native_set_player_stat(int,int,const char**,U8*,U32);
extern int native_ddl_header_version(const U8*),native_have_all_stats(int),native_have_stats(int,int);
extern void*volatile native_stats_ddl,*volatile native_stats_version_dvar;

enum{STATS=0xc400,SET=0xc408,F_CHECKSUM=0xc400,F_DDL=0xc402,F_FETCHED=0xc403,F_NOUPLOAD=0xc404,   /* a set as the game lays it out: the stats, then its flag bytes */
     HEAD=64,TOTAL=HEAD+STATS,ALL_ERRORS=-1,FS_EXISTS=-5,FS_NOT_FOUND=-6,
     ONLINE=4,ZOMBIES=16,SAVE_EVERY_MS=1000,RETRY_MS=15000,EARNED=0,UNLOCK_ALL=1,PREFERENCE=2,CLASSES=3,CLASS_MAX=0x7d0};
enum{FILE_NONE,FILE_NEW,FILE_LOADED,FILE_BACKUP,FILE_DAMAGED};
#define A64 __attribute__((aligned(64)))
static U8 sets[3][SET] A64;                       /* the mounted profile: the normal set (locations 0 and 1), the backup (2), the stable (3) */
static U8 parked[STATS] A64;                      /* the other profile's stats, once it has been read */
static U8 image[TOTAL] A64,readback[TOTAL+64] A64;
static U8 fs_client[0x1700] A64,fs_block[0xa80] A64,fs_source[0x300] A64;
static volatile int mounted;
/* of the mounted profile */
static int owner=-1,loaded,file_state,writable,version,zombies,fs_state,last_rc;
static U32 user,saved_crc,saves,failures,reads,gate,withheld,last_check,retry_at,fresh;
static void*home;
/* F121: which profile, the preference, and the state of the profile that is not mounted */
static int booted,slot,preference,preference_saved,switches,resets;
static struct{int loaded,file_state,writable;U32 saved_crc,fresh;}other;
static void*unlock_all;
/* F124: each profile's own class set */
static U8 classes[2][CLASS_MAX] A64;
static struct{int loaded,checked,file_state,writable,bytes,version;U32 saved_crc,retry_at;}class_set[2];
static U32 class_reads,class_saves,class_failures;static int class_rc;
static char sd_mount[128],path[224],scratch_path[232],status_text[224];

static int(*f_add)(void*,int),(*f_source)(void*,void*,int,void*,int),(*f_mount)(void*,void*,void*,char*,U32,int);
static int(*f_mkdir)(void*,void*,const char*,int),(*f_open)(void*,void*,const char*,const char*,int*,int),(*f_close)(void*,void*,int,int);
static int(*f_read)(void*,void*,void*,U32,U32,int,U32,int),(*f_write)(void*,void*,const void*,U32,U32,int,U32,int),(*f_flush)(void*,void*,int,int);
static int(*f_rename)(void*,void*,const char*,const char*,int),(*f_remove)(void*,void*,const char*,int);
static void(*f_init)(void*);

static char*put(char*p,const char*s){while(*s)*p++=*s++;*p=0;return p;}
static char*dec(char*p,U32 n){char t[12];int i=0;do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)*p++=t[--i];*p=0;return p;}
static char*hex8(char*p,U32 n){for(int i=28;i>=0;i-=4){U32 d=(n>>i)&15;*p++=(char)(d<10?'0'+d:'a'+d-10);}*p=0;return p;}
static void put32(U8*p,U32 v){p[0]=(U8)(v>>24);p[1]=(U8)(v>>16);p[2]=(U8)(v>>8);p[3]=(U8)v;}
static U32 get32(const U8*p){return (U32)p[0]<<24|(U32)p[1]<<16|(U32)p[2]<<8|p[3];}
static int same(const U8*a,const U8*b,U32 n){for(U32 i=0;i<n;++i)if(a[i]!=b[i])return 0;return 1;}
static U32 crc32(const U8*p,U32 n){
 static const U32 t[16]={0x00000000,0x1db71064,0x3b6e20c8,0x26d930ac,0x76dc4190,0x6b6b51f4,0x4db26158,0x5005713c,
                         0xedb88320,0xf00f9344,0xd6d6a3e8,0xcb61b38c,0x9b64c2b0,0x86d3d2d4,0xa00ae278,0xbdbdf21c};
 U32 c=~0u;
 for(U32 i=0;i<n;++i){c^=p[i];c=t[c&15]^(c>>4);c=t[c&15]^(c>>4);}
 return ~c;
}

/* ---- the hooks ---- */
static void make_new(void);
static int use(int controller){return mounted&&controller==owner&&!(session_modes&ONLINE);}
U8*unc_stats_buffer(int controller,const char*file,const char*function,int line,int location,int verify){
 if((U32)location<4&&use(controller)){++reads;return sets[location<2?0:location-1];}
 return saved_stats_buffer(controller,file,function,line,location,verify);
}
int unc_can_stat(int controller){
 if(use(controller)){++gate;return 1;}
 return saved_can_stat(controller);
}
int unc_write_stats(int controller){
 if(use(controller)){++withheld;return 0;}
 return saved_write_stats(controller);
}
void unc_reset_stats(int controller,int flag,int reason){
 if(use(controller)){++resets;make_new();return;}
 saved_reset_stats(controller,flag,reason);
}
int unc_have_all_stats(int controller){return use(controller)?1:native_have_all_stats(controller);}
int unc_have_stats(int controller,int location){return (U32)location<4&&use(controller)?1:native_have_stats(controller,location);}

/* ---- the files ---- */
static int fs_ready(void){
 if(fs_state)return fs_state>0;
 fs_state=-1;
 if(!pc_core_export("FSAddClient",&f_add)||!pc_core_export("FSInitCmdBlock",&f_init)||!pc_core_export("FSGetMountSource",&f_source)||
    !pc_core_export("FSMount",&f_mount)||!pc_core_export("FSMakeDir",&f_mkdir)||!pc_core_export("FSOpenFile",&f_open)||
    !pc_core_export("FSCloseFile",&f_close)||!pc_core_export("FSReadFile",&f_read)||!pc_core_export("FSWriteFile",&f_write)||
    !pc_core_export("FSFlushFile",&f_flush)||!pc_core_export("FSRename",&f_rename)||!pc_core_export("FSRemove",&f_remove))return 0;
 if(!f_add||!f_init||!f_source||!f_mount||!f_mkdir||!f_open||!f_close||!f_read||!f_write||!f_flush||!f_rename||!f_remove)return 0;
 if(f_add(fs_client,ALL_ERRORS))return 0;
 fs_state=1;return 1;
}
static const char*sd_root(void){
 if(!sd_mount[0]){
  f_init(fs_block);if(f_source(fs_client,fs_block,0,fs_source,ALL_ERRORS))return 0;
  f_init(fs_block);int rc=f_mount(fs_client,fs_block,fs_source,sd_mount,sizeof(sd_mount),ALL_ERRORS);
  if(rc&&rc!=FS_EXISTS){sd_mount[0]=0;return 0;}
  /* Another of the layer's clients mounts the card first, and a repeat mount may not fill in the path. */
  if(sd_mount[0]!='/')put(sd_mount,"/vol/external01");
 }
 return sd_mount;
}
static int make(const char*p){f_init(fs_block);int rc=f_mkdir(fs_client,fs_block,p,ALL_ERRORS);return rc&&rc!=FS_EXISTS;}
/* A file's path under one root, in path; with create, its folders are made on the way. which: a profile, or the preference. */
static int locate(int sd,int create,int which){
 const char*root=sd?sd_root():"/vol/content";if(!root)return 0;
 char*p=put(path,root);
 p=put(p,"/unbound");if(create&&make(path))return 0;
 p=put(p,"/profiles");if(create&&make(path))return 0;
 *p++='/';p=hex8(p,user);if(create&&make(path))return 0;
 *p++='/';p=put(p,zombies?"zm":"mp");
 if(which==PREFERENCE)put(p,"-preferences-v1.ddl");
 else if(which>=CLASSES){p=put(p,which==CLASSES+UNLOCK_ALL?"-unlock-all-systemlink-classes-v":"-earned-systemlink-classes-v");p=dec(p,(U32)class_set[which-CLASSES].version);put(p,"-r2.ddl");}
 else{p=put(p,which==UNLOCK_ALL?"-unlock-all-v":"-earned-v");p=dec(p,(U32)version);put(p,".ddl");}
 return 1;
}
/* The bytes of a file: the count, FS_NOT_FOUND when there is no such file, another negative number when it cannot be read.
   One byte more than a profile is asked for, so a longer file is seen as longer. */
static int read_all(const char*name){
 int fd=-1;f_init(fs_block);int rc=f_open(fs_client,fs_block,name,"r",&fd,ALL_ERRORS);
 if(rc)return rc==FS_NOT_FOUND?FS_NOT_FOUND:rc<0?rc:-1;
 f_init(fs_block);int n=f_read(fs_client,fs_block,readback,1,TOTAL+1,fd,0,ALL_ERRORS);
 f_init(fs_block);f_close(fs_client,fs_block,fd,ALL_ERRORS);
 return n==FS_NOT_FOUND?-1:n;
}
static int zr_valid_slot(const U8*b,int n,int expected){
 return n==TOTAL&&b[0]=='U'&&b[1]=='N'&&b[2]=='C'&&b[3]=='P'&&get32(b+4)==1&&b[8]==(zombies?'z':'m')&&b[9]==(U8)expected&&
        get32(b+12)==(U32)version&&get32(b+16)==STATS&&get32(b+20)==crc32(b+HEAD,STATS)&&native_ddl_header_version(b+HEAD)==version;
}
static int valid(const U8*b,int n){return zr_valid_slot(b,n,slot);}
static U32 console_user(void){
 U32 act=0;U32(*id)(void)=0;
 if(OSDynLoad_Acquire("nn_act.rpl",&act)||!act)return 0;
 if(OSDynLoad_FindExport(act,0,"GetPersistentId__Q2_2nn3actFv",&id)||!id)return 0;
 return id();
}
/* The mounted profile's file, once in a boot: the stats in sets[0] are the game's defaults when this is entered and the
   file's when it leaves with FILE_LOADED or FILE_BACKUP. */
static void load(void){
 file_state=FILE_NEW;writable=1;
 if(!fs_ready()){writable=0;last_rc=-1;return;}
 int damaged=0;
 for(int sd=0;sd<2;++sd){
  if(!locate(sd,0,slot))continue;
  int n=read_all(path);
  if(n>=0&&valid(readback,n)){memcpy(sets[0],readback+HEAD,STATS);file_state=FILE_LOADED;return;}
  if(n!=FS_NOT_FOUND)damaged=1;
  put(put(scratch_path,path),".bak");n=read_all(scratch_path);
  if(n>=0&&valid(readback,n)){memcpy(sets[0],readback+HEAD,STATS);file_state=FILE_BACKUP;writable=!damaged;return;}
 }
 /* A file that is there and is not this profile of this game and mode: it stays as it is, and so nothing is saved. */
 if(damaged){file_state=FILE_DAMAGED;writable=0;}
}
static int write_all(const char*name,U32 bytes){
 int fd=-1;f_init(fs_block);int rc=f_open(fs_client,fs_block,name,"w",&fd,ALL_ERRORS);if(rc)return rc<0?rc:-1;
 f_init(fs_block);int wrote=f_write(fs_client,fs_block,image,1,bytes,fd,0,ALL_ERRORS);
 f_init(fs_block);int flushed=f_flush(fs_client,fs_block,fd,ALL_ERRORS);
 f_init(fs_block);int closed=f_close(fs_client,fs_block,fd,ALL_ERRORS);
 return wrote!=(int)bytes?(wrote<0?wrote:-1):flushed?flushed:closed;
}
/* image holds a whole file of total bytes: it is written beside the old one, read back, and put in the old one's place */
static int commit(int which,U32 total){
 int rc=-1;
 for(int sd=0;sd<2;++sd){
  if(!locate(sd,1,which)){rc=-2;continue;}
  put(put(scratch_path,path),".tmp");
  rc=write_all(scratch_path,total);if(rc)continue;
  int n=read_all(scratch_path);if(n!=(int)total||!same(readback,image,total)){rc=-3;continue;}
  /* The new file is whole. The old one becomes the backup (an older backup goes), then the new one takes its name;
     if the last step fails the backup is the profile and the next load takes it. */
  char*end=put(scratch_path,path);put(end,".bak");
  f_init(fs_block);f_remove(fs_client,fs_block,scratch_path,ALL_ERRORS);
  f_init(fs_block);rc=f_rename(fs_client,fs_block,path,scratch_path,ALL_ERRORS);if(rc&&rc!=FS_NOT_FOUND)continue;
  put(end,".tmp");
  f_init(fs_block);rc=f_rename(fs_client,fs_block,scratch_path,path,ALL_ERRORS);if(rc)continue;
  return 0;
 }
 return rc?rc:-1;
}
static int save(U32 crc){
 if(!fs_ready())return -1;
 memset(image,0,HEAD);
 image[0]='U';image[1]='N';image[2]='C';image[3]='P';put32(image+4,1);image[8]=(U8)(zombies?'z':'m');image[9]=(U8)slot;
 put32(image+12,(U32)version);put32(image+16,STATS);put32(image+20,crc);
 memcpy(image+HEAD,sets[0],STATS);
 return commit(slot,TOTAL);
}
/* The preference: one byte, 1 off, 2 on. No file, or any other byte: off. */
static int load_preference(void){
 if(!fs_ready())return 0;
 for(int sd=0;sd<2;++sd){
  if(!locate(sd,0,PREFERENCE))continue;
  if(read_all(path)==1&&(readback[0]==1||readback[0]==2))return readback[0]==2;
 }
 return 0;
}
static int save_preference(int on){
 if(!fs_ready())return -1;
 image[0]=(U8)(on?2:1);
 int rc=-1;
 for(int sd=0;sd<2;++sd){
  if(!locate(sd,1,PREFERENCE)){rc=-2;continue;}
  rc=write_all(path,1);if(!rc)return 0;
 }
 return rc?rc:-1;
}

/* ---- F124: class sets of their own ---- */
static int use(int);
static int class_valid(const U8*b,int n,int s){
 int bytes=class_set[s].bytes,v=class_set[s].version;
 return n==HEAD+bytes&&b[0]=='U'&&b[1]=='N'&&b[2]=='C'&&b[3]=='C'&&get32(b+4)==1&&b[8]=='m'&&b[9]==(U8)s&&
        get32(b+12)==(U32)v&&get32(b+16)==(U32)bytes&&get32(b+20)==crc32(b+HEAD,(U32)bytes)&&native_ddl_header_version(b+HEAD)==v;
}
/* A profile's class set, once in a boot: a copy of the game's buffer, then the set's file if it has a valid one. */
static void class_load(int s){
 if(zombies||class_set[s].loaded||owner<0)return;
 int bytes=gamer_exe_size();const U8*game=saved_exe_buffer(owner);
 if(bytes<=16||bytes>CLASS_MAX||!game)return;                  /* the game's settings are not there yet: its own classes stay in use */
 int v=native_ddl_header_version(game);
 if(v<=0||v>9999)return;
 memcpy(classes[s],game,(U32)bytes);
 class_set[s].bytes=bytes;class_set[s].version=v;class_set[s].file_state=FILE_NEW;class_set[s].writable=1;class_set[s].saved_crc=0;class_set[s].retry_at=0;
 class_set[s].loaded=1;
 if(!fs_ready()){class_set[s].writable=0;return;}
 int damaged=0;
 for(int sd=0;sd<2;++sd){
  if(!locate(sd,0,CLASSES+s))continue;
  int n=read_all(path);
  if(n>=0&&class_valid(readback,n,s)){memcpy(classes[s],readback+HEAD,(U32)bytes);class_set[s].file_state=FILE_LOADED;class_set[s].saved_crc=crc32(classes[s],(U32)bytes);return;}
  if(n!=FS_NOT_FOUND)damaged=1;
  put(put(scratch_path,path),".bak");n=read_all(scratch_path);
  if(n>=0&&class_valid(readback,n,s)){memcpy(classes[s],readback+HEAD,(U32)bytes);class_set[s].file_state=FILE_BACKUP;class_set[s].writable=!damaged;return;}
 }
 if(damaged){class_set[s].file_state=FILE_DAMAGED;class_set[s].writable=0;}
}
/* CACRoot operations target private scratch copies, including the ten public rows in the stats DDL.
   If the loadout table isn't ready or readback fails, leave both original buffers intact and retry. */
static void class_prepare(void){
 if(zombies||!mounted||!use(owner)||class_set[slot].checked)return;
 class_load(slot);
 if(!class_set[slot].loaded)return;
 if(version==239&&class_set[slot].version==48){
  int reset=class_set[slot].file_state==FILE_NEW;
  if(!reset&&slot==EARNED){
   int lock=unc_class_editor_lock();
   if(lock<0)return;
   reset=lock>0;
  }
  if(reset){
   U32 bytes=(U32)class_set[slot].bytes;
   memcpy(readback+HEAD,classes[slot],bytes);memcpy(image+HEAD,sets[0],STATS);
   if(!unc_seed_classes(owner,readback+HEAD,image+HEAD))return;
   memcpy(classes[slot],readback+HEAD,bytes);memcpy(sets[0],image+HEAD,STATS);
   memcpy(sets[2],sets[0],STATS);
  }
 }
 class_set[slot].checked=1;
}
void unc_reset_locked_classes(void){
 if(!mounted||slot!=EARNED||zombies||!use(owner)||!Sys_IsMainThread())return;
 class_set[slot].checked=0;
 class_prepare();
}
static void class_save_if_changed(U32 now,int force){
 if(zombies||!class_set[slot].checked||!class_set[slot].writable)return;
 U32 bytes=(U32)class_set[slot].bytes,crc=crc32(classes[slot],bytes);
 if(crc==class_set[slot].saved_crc&&class_set[slot].file_state==FILE_LOADED)return;
 if(!force&&class_set[slot].retry_at&&(int)(now-class_set[slot].retry_at)<0)return;
 if(!fs_ready())return;
 memset(image,0,HEAD);
 image[0]='U';image[1]='N';image[2]='C';image[3]='C';put32(image+4,1);image[8]='m';image[9]=(U8)slot;
 put32(image+12,(U32)class_set[slot].version);put32(image+16,bytes);put32(image+20,crc);
 memcpy(image+HEAD,classes[slot],bytes);
 class_rc=commit(CLASSES+slot,HEAD+bytes);
 if(class_rc){++class_failures;class_set[slot].retry_at=now+RETRY_MS;if(!class_set[slot].retry_at)class_set[slot].retry_at=1;return;}
 ++class_saves;class_set[slot].saved_crc=crc;class_set[slot].retry_at=0;class_set[slot].file_state=FILE_LOADED;
}
static int class_use(int controller){return use(controller)&&!zombies&&class_set[slot].loaded;}
/* GamerProfile_GetCACRoot(controller) answers in two registers: the buffer, then the class root's state. As one 64-bit value: buffer high, state low. */
unsigned long long unc_cac_root(int controller){
 unsigned long long root=saved_cac_root(controller);
 if(class_use(controller)){++class_reads;return (unsigned long long)(U32)(__UINTPTR_TYPE__)classes[slot]<<32|(U32)root;}
 return root;
}
U8*unc_exe_buffer(int controller){return class_use(controller)?classes[slot]:saved_exe_buffer(controller);}
/* for the support log: <none|new|loaded|backup|damaged>[,readonly] v=<version> bytes= saves= failed= rc= reads=, for the mounted profile's set */
const char*unc_classes_status(void){
 static const char*const names[5]={"none","new","loaded","backup","damaged"};static char text[112];
 int s=slot==UNLOCK_ALL;
 char*p=put(text,class_set[s].loaded?names[class_set[s].file_state]:"none");if(class_set[s].loaded&&!class_set[s].writable)p=put(p,",readonly");
 p=put(p," v=");p=dec(p,(U32)class_set[s].version);p=put(p," bytes=");p=dec(p,(U32)class_set[s].bytes);
 p=put(p," saves=");p=dec(p,class_saves);p=put(p," failed=");p=dec(p,class_failures);
 p=put(p," rc=");if(class_rc<0){*p++='-';p=dec(p,(U32)-class_rc);}else p=dec(p,(U32)class_rc);
 p=put(p," reads=");dec(p,class_reads);
 return text;
}

/* ---- mounting ---- */
static int in_match(void){for(U32 i=0;i<4;++i)if(*(volatile U32*)(client_ui+i*0x464+8)==10)return 1;return 0;}
static int wanted(void){
 if(session_modes&ONLINE)return 0;
 if(active||host_enabled())return 1;
 if(!home)home=Dvar_FindVar("ub_unc_home");
 const char*s=home?mm_dvar_text(home):0;
 return s&&s[0]=='1'&&!s[1];
}
static void flags(U8*set){set[F_CHECKSUM]=0;set[F_DDL]=1;set[F_FETCHED]=1;set[F_NOUPLOAD]=1;}
static void announce(void){Dvar_SetFromStringByName("ub_unc_profile",!mounted?"":slot==UNLOCK_ALL?"unlockall":"earned");}
/* A new player's stats, as the game makes them (LiveStats_InitStatsBuffer): the stats definition's defaults, the mode's
   stats_init.cfg, then the stats version. The last two go through the hooks above, into UNC's set, so the profile must
   be the mounted one. */
static void init_commands(void){
 static const char*const version_path[3]={"PlayerStatsList","STATS_VERSION","StatValue"};
 fresh=0;
 native_command(-1,owner,zombies?"exec zm/stats_init.cfg":"exec mp/stats_init.cfg",0);
 void*d=native_stats_version_dvar;
 if(d)native_set_player_stat(owner,3,(const char**)version_path,sets[0],(U32)Dvar_GetInt(d));
}
static void make_new(void){
 void*definition=native_stats_ddl;
 if(!definition)return;
 memset(sets[0],0,STATS);native_ddl_reset(sets[0],STATS,definition);
 memcpy(sets[2],sets[0],STATS);
 for(int i=0;i<3;++i)flags(sets[i]);
 init_commands();
 unc_reset_locked_classes();
}
/* The mounted profile's stats are in sets[0]: the rest of the block follows from them. */
static void settle(void){
 memcpy(sets[2],sets[0],STATS);
 for(int i=0;i<3;++i)flags(sets[i]);
}
static void read_slot(void*definition,int defaults_ready){
 if(!defaults_ready){memset(sets,0,sizeof(sets));native_ddl_reset(sets[0],STATS,definition);}
 load();loaded=1;fresh=file_state!=FILE_LOADED&&file_state!=FILE_BACKUP;
 saved_crc=fresh?0:crc32(sets[0],STATS);
}
static void publish_preference(void){Dvar_SetFromStringByName("ub_unc_unlock_all",preference?"1":"0");}
static void ach_read_mp(void);                   /* F125, below */
static int mount(void){
 void*definition=native_stats_ddl;
 if(!definition)return 0;                                   /* the game has not loaded its stats definition yet */
 int defaults_ready=0;
 if(!booted){
  memset(sets,0,sizeof(sets));
  native_ddl_reset(sets[0],STATS,definition);defaults_ready=1;
  version=native_ddl_header_version(sets[0]);zombies=(session_modes&ZOMBIES)!=0;
  if(version<=0||version>9999)return 0;
  if(fs_ready())user=console_user();
  /* Always read MP earned once, even on a cold boot straight into the sandbox. */
  preference=preference_saved=load_preference();slot=zombies&&preference?UNLOCK_ALL:EARNED;
  booted=1;publish_preference();
 }
 if(!loaded)read_slot(definition,defaults_ready);
 owner=client_controller(primary_client());
 if(owner<0||owner>3)return 0;
 ach_read_mp();
 mounted=1;
 settle();
 if(fresh)init_commands();
 announce();
 return 1;
}
static void save_if_changed(U32 now,int force){
 if(!writable)return;
 U32 crc=crc32(sets[0],STATS);
 if(crc==saved_crc&&file_state==FILE_LOADED)return;          /* a new profile, or one taken from the backup, gets its file at once */
 if(!force&&retry_at&&(int)(now-retry_at)<0)return;
 last_rc=save(crc);
 if(last_rc){++failures;retry_at=now+RETRY_MS;if(!retry_at)retry_at=1;return;}
 ++saves;saved_crc=crc;retry_at=0;if(file_state==FILE_NEW||file_state==FILE_BACKUP)file_state=FILE_LOADED;
}
/* A late host flag may arrive in the initial game state. Defer writes until the match ends. */
static void swap_profiles(U32 now,int save_first){
 void*definition=native_stats_ddl;
 if(!definition)return;
 if(save_first){save_if_changed(now,1);class_save_if_changed(now,1);}
 memcpy(image+HEAD,sets[0],STATS);
 int had=other.loaded,l=loaded,f=file_state,w=writable;U32 c=saved_crc,fr=fresh;
 if(had)memcpy(sets[0],parked,STATS);
 memcpy(parked,image+HEAD,STATS);
 loaded=other.loaded;file_state=other.file_state;writable=other.writable;saved_crc=other.saved_crc;fresh=other.fresh;
 other.loaded=l;other.file_state=f;other.writable=w;other.saved_crc=c;other.fresh=fr;
 slot=slot==EARNED?UNLOCK_ALL:EARNED;retry_at=0;++switches;
 if(!had){
  /* read_slot clears the whole block; the stats just parked are safe in parked */
  read_slot(definition,0);
 }
 settle();
 if(fresh)init_commands();
 class_prepare();
 announce();
}
/* Only the local control changes this preference. Neither a party flag nor game state is written here. */
int unc_local_unlock(void){return preference;}
static void read_preference(void){
 if(!unlock_all)unlock_all=Dvar_FindVar("ub_unc_unlock_all");
 const char*s=unlock_all?mm_dvar_text(unlock_all):0;
 if(s&&(s[0]=='0'||s[0]=='1')&&!s[1])preference=s[0]=='1';else publish_preference();
}
static void follow_policy(U32 now,int match,int initial){
 if(!match)read_preference();
 if(zombies&&(match||active||host_enabled()))return;
 int target=(zombies?preference:unc_effective_unlock())?UNLOCK_ALL:EARNED;
 if(target!=slot)swap_profiles(now,!match&&!initial);
 else if(initial)class_prepare();
}
void unc_profile_follow_policy(void){
 if(mounted&&!(session_modes&ONLINE)&&Sys_IsMainThread())follow_policy(Sys_Milliseconds(),in_match(),0);
}
void unc_profile_frame(void){
 if(!Sys_IsMainThread())return;
 U32 now=Sys_Milliseconds();
 int want=wanted();
 if(!mounted){
  if(want&&(!last_check||now-last_check>=SAVE_EVERY_MS)){
   last_check=now?now:1;
   if(mount())follow_policy(now,in_match(),1);
  }
  return;
 }
 int match=in_match();
 if(want)follow_policy(now,match,0);
 if(match)return;                                            /* a save blocks the main thread on the card */
 if(preference!=preference_saved&&!save_preference(preference))preference_saved=preference;
 if(!want){
  save_if_changed(now,1);class_save_if_changed(now,1);
  mounted=0;owner=-1;announce();
  return;
 }
 if(now-last_check>=SAVE_EVERY_MS){last_check=now?now:1;class_prepare();save_if_changed(now,0);class_save_if_changed(now,0);}
}
/* ---- F125: achievements ----
   As the Windows build (cl_identity_file.cpp, live_steam_client.cpp): an achievement is a marker, an empty file named
   by its id, <root>/unbound/profiles/<user>/achievements-v1/<ID>, shared by Multiplayer and Zombies and by both
   profiles. An id is upper-case letters, digits and "_", begins MP_ or ZM_, at most 40 characters. The five
   Multiplayer ones (MP_MISC_1..5) are not earned on the unlock-all profile. A marker made for the first time is said
   in the match ("Achievement unlocked: ..."); one that is there already says nothing. ub_unc_ach_mp carries the five
   Multiplayer ones as five digits, for the Barracks. Not here: the list of the fifty Zombies ones (their ids are
   whatever the scripts send), and Big Leagues (MP_MISC_3, a league play one). */
extern void native_game_message(int,const char*);extern const char*native_va(const char*,...);
static U32 ach_new,ach_known,ach_refused;static char ach_mp[6]="00000";static int ach_mp_read;
static int ach_locate(const char*id,int sd,int create){
 const char*root=sd?sd_root():"/vol/content";if(!root)return 0;
 char*p=put(path,root);
 p=put(p,"/unbound");if(create&&make(path))return 0;
 p=put(p,"/profiles");if(create&&make(path))return 0;
 *p++='/';p=hex8(p,user);if(create&&make(path))return 0;
 p=put(p,"/achievements-v1");if(create&&make(path))return 0;
 *p++='/';put(p,id);return 1;
}
static int ach_exists(const char*id){
 for(int sd=0;sd<2;++sd){
  if(!ach_locate(id,sd,0))continue;
  int fd=-1;f_init(fs_block);
  if(!f_open(fs_client,fs_block,path,"r",&fd,ALL_ERRORS)){f_init(fs_block);f_close(fs_client,fs_block,fd,ALL_ERRORS);return 1;}
 }
 return 0;
}
static int ach_create(const char*id){
 for(int sd=0;sd<2;++sd){
  if(!ach_locate(id,sd,1))continue;
  int fd=-1;f_init(fs_block);
  if(f_open(fs_client,fs_block,path,"w",&fd,ALL_ERRORS))continue;
  f_init(fs_block);if(!f_close(fs_client,fs_block,fd,ALL_ERRORS))return 1;
 }
 return 0;
}
static int ach_id_ok(const char*id){
 U32 n=0;if(!id)return 0;
 for(;id[n];++n){char c=id[n];if(n>=40||!((c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='_'))return 0;}
 return n>3&&id[2]=='_'&&((id[0]=='M'&&id[1]=='P')||(id[0]=='Z'&&id[1]=='M'));
}
static int ach_mp_index(const char*id){static const char pre[]="MP_MISC_";for(int i=0;i<8;++i)if(id[i]!=pre[i])return -1;return id[8]>='1'&&id[8]<='5'&&!id[9]?id[8]-'1':-1;}
static void ach_read_mp(void){
 if(ach_mp_read||!fs_ready()||!user)return;
 ach_mp_read=1;
 for(int i=0;i<5;++i){char id[10]="MP_MISC_1";id[8]=(char)('1'+i);if(ach_exists(id))ach_mp[i]='1';}
 Dvar_SetFromStringByName("ub_unc_ach_mp",ach_mp);
}
/* 1 when the marker was made now; announce_to is the local client to tell in the match, or -1 */
int unc_achievement(const char*id,int announce_to){
 if(!mounted||(session_modes&ONLINE)||!ach_id_ok(id)||!fs_ready()||!user){++ach_refused;return 0;}
 int mp=ach_mp_index(id);
 if(mp>=0&&slot==UNLOCK_ALL){++ach_refused;return 0;}
 if(mp>=0&&ach_mp[mp]=='1'){++ach_known;return 0;}
 int had=ach_exists(id);
 if(!had&&!ach_create(id)){++ach_refused;return 0;}
 if(mp>=0){ach_mp[mp]='1';Dvar_SetFromStringByName("ub_unc_ach_mp",ach_mp);}
 if(had){++ach_known;return 0;}
 ++ach_new;
 if(announce_to>=0&&in_match()){
  static const char*const names[5]={"Welcome to the Club","Welcome to the Penthouse","Big Leagues","Trained Up","Party Animal"};
  native_game_message(announce_to,native_va("Achievement unlocked: %s",mp>=0?names[mp]:id));
 }
 return 1;
}
/* for the support log: new= known= refused= mp=<the five Multiplayer ones> */
const char*unc_achievement_status(void){
 static char text[64];
 char*p=put(text,"new=");p=dec(p,ach_new);p=put(p," known=");p=dec(p,ach_known);p=put(p," refused=");p=dec(p,ach_refused);p=put(p," mp=");put(p,ach_mp);
 return text;
}
/* ---- F133: a small note of the console user's ----
   A few bytes kept for the console user, shared by Multiplayer and Zombies and by both profiles:
   <root>/unbound/profiles/<user>/<name>, the content folder first and then the SD card, as the profiles. For the message of
   the day's last acknowledged revision (unc_motd.c). Read: the bytes (a text end is added), 0 when there is no such note
   (or one that does not fit), -2 when the files cannot be reached now. Write: 0 when written. Main thread only. */
static int note_locate(const char*name,int sd,int create){
 U32 u=user?user:console_user();
 const char*root=sd?sd_root():"/vol/content";if(!root)return 0;
 char*p=put(path,root);
 p=put(p,"/unbound");if(create&&make(path))return 0;
 p=put(p,"/profiles");if(create&&make(path))return 0;
 *p++='/';p=hex8(p,u);if(create&&make(path))return 0;
 *p++='/';put(p,name);return 1;
}
int unc_profile_note_read(const char*name,char*out,U32 cap){
 if(!Sys_IsMainThread()||!fs_ready())return -2;
 int reached=0;
 for(int sd=0;sd<2;++sd){
  if(!note_locate(name,sd,0))continue;
  reached=1;
  int n=read_all(path);
  if(n>0&&(U32)n<cap){memcpy(out,readback,(U32)n);out[n]=0;return n;}
 }
 return reached?0:-2;
}
int unc_profile_note_write(const char*name,const char*text,U32 n){
 if(!Sys_IsMainThread()||!fs_ready()||!n||n>64)return -2;
 memcpy(image,text,n);
 int rc=-1;
 for(int sd=0;sd<2;++sd){
  if(!note_locate(name,sd,1)){rc=-2;continue;}
  rc=write_all(path,n);if(!rc)return 0;
 }
 return rc?rc:-1;
}
/* F126: is this a session UNC's progression belongs to? A System Link session that is not online, or a UNC match joined
   directly: direct.c runs that one as Private alone (no offline, System Link or Online bit; 8 of the four session
   bits), with the join active. The Windows build's tests are for the System Link bit, which every UNC session has
   there; asking for it here left a directly joined match with no scoreboard levels, no rank token and no earning. */
int unc_link_session(void){
 U32 m=session_modes;
 return !(m&ONLINE)&&((m&2)||((m&15)==8&&active));
}
/* for unc_award.c and unc_progress.c: one of UNC's sets (0 normal, 1 backup, 2 stable) while a profile is mounted and the
   session is not online, else 0; the controller that owns it; which profile it is (-1 none, 0 earned, 1 unlock-all) */
U8*unc_profile_stats(int which){return mounted&&!(session_modes&ONLINE)&&(U32)which<3?sets[which]:0;}
/* The parked profile is for display only. Never hand it to an award or a Prestige mutation. */
const U8*unc_profile_earned(void){
 if(!mounted||zombies||(session_modes&(ONLINE|ZOMBIES)))return 0;
 return slot==EARNED?sets[0]:other.loaded?parked:0;
}
int unc_profile_owner(void){return mounted?owner:-1;}
int unc_profile_slot(void){return mounted&&!(session_modes&ONLINE)?slot:-1;}
/* the stable set becomes a copy of the normal one: what the game's LiveStats_MakeStableStatsBuffer does for an online player before a match */
void unc_profile_make_stable(void){memcpy(sets[2],sets[0],STATS);flags(sets[2]);}
/* for the support log: state=<mounted|idle> file=<none|new|loaded|backup|damaged> v=<version> user=<id> saves= failed= rc= reads= gate= withheld= */
const char*unc_profile_status(void){
 static const char*const names[5]={"none","new","loaded","backup","damaged"};
 char*p=put(status_text,mounted?"state=mounted file=":"state=idle file=");
 p=put(p,names[file_state]);if(loaded&&!writable)p=put(p,",readonly");
 p=put(p," v=");p=dec(p,(U32)version);p=put(p," user=");p=hex8(p,user);
 p=put(p," saves=");p=dec(p,saves);p=put(p," failed=");p=dec(p,failures);
 p=put(p," rc=");if(last_rc<0){*p++='-';p=dec(p,(U32)-last_rc);}else p=dec(p,(U32)last_rc);
 p=put(p," reads=");p=dec(p,reads);p=put(p," gate=");p=dec(p,gate);p=put(p," withheld=");dec(p,withheld);
 return status_text;
}
/* F121, for the support log: profile=<earned|unlockall> pref=<0|1> switches= resets= */
const char*unc_profile_slot_status(void){
 static char text[64];
 char*p=put(text,slot==UNLOCK_ALL?"profile=unlockall pref=":"profile=earned pref=");p=dec(p,(U32)preference);
 p=put(p," switches=");p=dec(p,(U32)switches);p=put(p," resets=");dec(p,(U32)resets);
 return text;
}

/* UI2: read-only views for the Zombies Barracks. No switch, save, init,
   stats fetch, unlock change or call through UNC's stats-buffer hook. */
extern const U8*zr_retail_set(int,int,int);
static int zr_safe(void){
 return mounted&&loaded&&zombies&&version==50&&native_stats_ddl&&
        (session_modes&(ONLINE|ZOMBIES))==ZOMBIES&&(U32)owner<4&&
        Sys_IsMainThread()&&!in_match();
}
const U8*zr_earned(void){
 if(!zr_safe())return 0;
 if(slot==EARNED)return sets[0];
 if(other.loaded)return parked;
 /* Cold start into the sandbox. Read only an existing verified earned image
    for this user. readback is shared scratch, consumed immediately. */
 if(!user||!fs_ready())return 0;
 for(int sd=0;sd<2;++sd){
  if(!locate(sd,0,EARNED))continue;
  for(int bank=0;bank<2;++bank){
   if(bank)put(put(scratch_path,path),".bak");
   int n=read_all(bank?scratch_path:path);
   if(zr_valid_slot(readback,n,EARNED))return readback+HEAD;
  }
 }
 return 0;
}
const U8*zr_stock(void){
 if(!zr_safe()||!native_have_stats(owner,0))return 0;
 const U8*b=zr_retail_set(owner,0,0);
 if(!b||!b[F_DDL]||!b[F_FETCHED]||native_ddl_header_version(b)!=version)return 0;
 return b;
}
