/* F89: Choose Class in a UNC match that was joined directly. A direct join (direct.c begin) runs the session as
   Private alone: no offline, System Link or Online bit. For custom classes, BG_UnlockablesGetLocalCACRoot hands back
   the System Link classes (GamerProfile_GetCACRoot) only when Com_SessionMode_IsMode(SYSTEMLINK) holds; otherwise
   it reads the online stats, which UNC never fills. So the in-match menu drew every custom class with no weapons,
   names or images, while the host, which F82 sends the System Link classes, spawned the right ones.

   That one IsMode call (0x0200fa44) comes here instead. A session that is Private alone reads the System Link
   classes, the ones the UNC editor edits and F82 sends; every other session gets the native answer. Lobby matches
   already carry System Link, and an online private match carries Online, so both stay native. ub_class_root
   records the first time a console used it, for the support log. */
typedef unsigned U32;
extern volatile U32 session_modes;
extern int Com_SessionMode_IsMode(int),Sys_IsMainThread(void);
extern void Dvar_SetFromStringByName(const char*,const char*);
#define SESSIONMODE_SYSTEMLINK 1
#define SESSION_BITS 15u  /* offline 1, system link 2, online 4, private 8; zombies (16) is not a session kind */
#define PRIVATE_ONLY 8u
int unc_cac_profile_mode(int mode){
 if(mode==SESSIONMODE_SYSTEMLINK&&(session_modes&SESSION_BITS)==PRIVATE_ONLY){
  static int noted;
  if(!noted&&Sys_IsMainThread()){noted=1;Dvar_SetFromStringByName("ub_class_root","system_link_profile");}
  return 1;
 }
 return Com_SessionMode_IsMode(mode);
}

/* v48 GamerProfile and v239 cacloadouts have five and ten customClass rows respectively.
   Never address ten rows on the settings root or on the custom-match / league roots.
   The caller supplies two temporary DDL copies. Publish both only after readback succeeds.
   The Wii U returns CACRoot in r3:r4, with the DDL state in the low word. */
typedef unsigned char ClassByte;
typedef struct{ClassByte*buffer;U32 state;}ClassRoot;
extern unsigned long long saved_cac_root(int),native_public_cac(int);
extern void native_equip_default(const ClassRoot*,int,int,int);
extern int native_default_item(int,int),native_class_item(const ClassRoot*,int,int),native_item_valid(int);
enum{SETTINGS_ROWS=5,PUBLIC_ROWS=10,PRIMARY=0};

static int equip_rows(const ClassRoot*root,int count,const int primary[SETTINGS_ROWS]){
 for(int i=0;i<count;++i){
  int source=i%SETTINGS_ROWS;
  /* 0..4 are the custom assault, SMG, LMG, CQB and sniper defaults. 10..14 are the presets. */
  native_equip_default(root,i,source,1);
  if(native_class_item(root,i,PRIMARY)!=primary[source])return 0;
 }
 return 1;
}
int unc_seed_classes(int owner,ClassByte*settings,ClassByte*stats){
 if((U32)owner>=4||!settings||!stats||(session_modes&(4u|16u)))return 0;
 ClassRoot local={settings,(U32)saved_cac_root(owner)};
 ClassRoot public_root={stats,(U32)native_public_cac(owner)};
 if(!local.state||!public_root.state)return 0;
 int primary[SETTINGS_ROWS];
 for(int i=0;i<SETTINGS_ROWS;++i){
  primary[i]=native_default_item(i,PRIMARY);
  if(primary[i]<=0||primary[i]>=256||!native_item_valid(primary[i]))return 0;
 }
 return equip_rows(&local,SETTINGS_ROWS,primary)&&equip_rows(&public_root,PUBLIC_ROWS,primary);
}
