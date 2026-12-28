/* F112: a map whose files are not installed is not offered by the game's own map lists.

   The game keeps one list of maps for the mode it runs in (uiInfo, 0x113cf2b0 + 0x9644): a count, the number of rows the
   player owns, then up to 32 rows of 0x70 bytes that UI_LoadMaps copies from mp/mapsTable.csv or zm/mapstable.csv. Eighteen
   functions read it and none reads the table again: the Lua GetMaps (the Zombies globe's pins, the Multiplayer map
   picker), the .menu feeders, IsMapValid, the name lookups. Every list among them offers a row only if
   Content_PlayerHasDLCForMapPackIndex(row's pack index) says yes; this project's RPL has answered yes to every pack since
   July, so a DLC map with no files was listed like any other.

   What this file does:
     - after every UI_LoadMaps (it runs at UI start and again when the game finds a DLC package) each row whose zone file
       does not open gets a reserved pack index, and that one index is the only "no" the pack question gives. So every
       list drops the row by its own rule. The list keeps its size and order: a name lookup still finds an absent map (a
       UNC host on a map this console lacks still shows the map's name), and nothing that indexes the list moves.
     - IsMapValid (through Content_PlayerHasDLCForMap) is false for a row marked absent and true for anything else,
       names the table does not hold included (a loader-mod or custom map), so the lobby resets a remembered absent map
       and leaves a custom one alone.
     - DoesPartyHaveDLCForMap is false for a row marked absent; otherwise the game's own answer.

   Rules:
     - a row with pack index 0 is one of the game's own maps and is never hidden. The first of them is opened as a
       control: if that fails, the answers cannot be trusted and nothing is hidden.
     - "absent" is the file system saying not found for <language>/<zone>.ff after the stream override (the list DLC and
       sd:/unbound/content use). Any other failure is "cannot tell" and the row stays.
     - the row zm_custom has no zone: it is the Custom Maps pin, there while a custom Zombies map is listed
       (custom_maps.c).
     - nothing is hidden if that would hide every row.
   The file probes run once per UI_LoadMaps; a later refresh (custom_maps.c, when the menu asks) reuses the answers
   and only asks again where the answer was "cannot tell". */
#include "endpoint.h"
extern void FSInitCmdBlock(void*);
extern int FSAddClient(void*,int),FSOpenFile(void*,void*,const char*,const char*,int*,int),FSCloseFile(void*,void*,int,int);
extern int mm_language(void);
extern const char*mm_language_name(int);
extern int mm_stream_override(const char*,char*,int);
extern void Dvar_SetFromStringByName(const char*,const char*);
extern int Sys_IsMainThread(void);
extern U8 native_map_list[];
extern void saved_load_maps(void);
extern int saved_party_has_map(void*);
extern const char*native_hks_tolstring(void*,const void*,U32*);
extern int cm_refresh(void),cm_listed(int zm);                      /* custom_maps.c */

#ifndef LUA_TOP        /* a host test, where a pointer is wider, moves these two apart */
#define LUA_TOP 0x24
#define LUA_BASE 0x28
#endif
enum{ROWS=32,ROW=0x70,ROW_NAME=0x20,ROW_NAME_BYTES=0x18,ROW_PACK=0x6c,LIST_COUNT=0,LIST_SHOWN=4,LIST_ROWS=8,
     MAP_ABSENT_PACK=15,FS_NOT_FOUND=-6,ALL_ERRORS=-1};
enum{PRESENT=1,ABSENT=0,UNKNOWN=-1};

static U8 fs_client[0x1700] __attribute__((aligned(64))),fs_command[0xa80] __attribute__((aligned(64)));
static int fs_ready;
static U32 fs_busy;
/* One owner at a time for the client and its command block, shared with custom_maps.c. */
int map_fs_enter(void){
 if(__atomic_exchange_n(&fs_busy,1,__ATOMIC_ACQUIRE))return 0;
 if(!fs_ready){FSInitCmdBlock(fs_command);if(FSAddClient(fs_client,ALL_ERRORS)){__atomic_store_n(&fs_busy,0,__ATOMIC_RELEASE);return 0;}fs_ready=1;}
 return 1;
}
void map_fs_leave(void){__atomic_store_n(&fs_busy,0,__ATOMIC_RELEASE);}
void*map_fs_client(void){return fs_client;}
void*map_fs_command(void){return fs_command;}

static U32 length_of(const char*s){U32 n=0;while(s[n])++n;return n;}
static char lower(char c){return c>='A'&&c<='Z'?(char)(c+32):c;}
static int same_name(const char*a,const char*b){while(*a&&lower(*a)==lower(*b)){++a;++b;}return *a==*b;}
/* The game's language folder, lower case; 0 if the game has none to give. */
int map_language(char out[25]){
 const char*name=mm_language_name(mm_language());U32 n=0;
 if(!name||!*name)return 0;
 for(;name[n];++n){char c=lower(name[n]);if(n>=24||c<'a'||c>'z')return 0;out[n]=c;}
 out[n]=0;return 1;
}
/* A file under content, "@lang" standing for the language folder. Call between map_fs_enter and map_fs_leave. */
int map_file_state(const char*relative){
 char path[200],resolved[640],language[25];U32 n=0;const char*prefix="/vol/content/";
 if(!relative||!*relative||*relative=='/'||!map_language(language))return UNKNOWN;
 while(*prefix)path[n++]=*prefix++;
 for(const char*p=relative;*p;){
  if(p[0]=='@'&&p[1]=='l'&&p[2]=='a'&&p[3]=='n'&&p[4]=='g'){for(const char*l=language;*l;++l){if(n>=sizeof(path)-1)return UNKNOWN;path[n++]=*l;}p+=5;continue;}
  if(p[0]=='.'&&p[1]=='.')return UNKNOWN;
  if(n>=sizeof(path)-1)return UNKNOWN;
  path[n++]=*p++;
 }
 path[n]=0;resolved[0]=0;
 /* The registered stream override, as the zone loader follows it: DLC and SD files are not under /vol/content. */
 mm_stream_override(path,resolved,sizeof(resolved));resolved[sizeof(resolved)-1]=0;
 int fd=-1,rc=FSOpenFile(fs_client,fs_command,resolved[0]?resolved:path,"r",&fd,ALL_ERRORS);
 if(rc&&resolved[0]&&!same_name(resolved,path))rc=FSOpenFile(fs_client,fs_command,path,"r",&fd,ALL_ERRORS);
 if(!rc){FSCloseFile(fs_client,fs_command,fd,ALL_ERRORS);return PRESENT;}
 return rc==FS_NOT_FOUND?ABSENT:UNKNOWN;
}
int map_zone_state(const char*zone){
 char file[48];U32 n=0;const char*head="@lang/";
 if(!zone)return UNKNOWN;
 while(*head)file[n++]=*head++;
 for(;*zone;++zone){char c=*zone;if(n>=40||!((c>='a'&&c<='z')||(c>='0'&&c<='9')||c=='_'))return UNKNOWN;file[n++]=c;}
 if(n==6)return UNKNOWN;
 file[n++]='.';file[n++]='f';file[n++]='f';file[n]=0;
 return map_file_state(file);
}

static struct{int valid,count,pack[ROWS],state[ROWS];char name[ROWS][ROW_NAME_BYTES];}table;
static struct{int rows,hidden,unknown,control;U32 runs;char names[240];}last;
static U32 publish_pending;
static U8*row(int i){return native_map_list+LIST_ROWS+i*ROW;}
static int*word(U8*p){return (int*)p;}
static int row_count(void){int n=*word(native_map_list+LIST_COUNT);return n>0&&n<=ROWS?n:0;}
static int custom_row(const char*name){return same_name(name,"zm_custom");}
static void number(char**p,const char*label,int v){
 char t[12];int i=0;U32 u=v<0?0u-(U32)v:(U32)v;while(*label)*(*p)++=*label++;if(v<0)*(*p)++='-';
 do{t[i++]=(char)('0'+u%10);u/=10;}while(u);while(i)*(*p)++=t[--i];**p=0;
}
static void publish(void){
 char text[96],*p=text;
 if(!Sys_IsMainThread()){__atomic_store_n(&publish_pending,1,__ATOMIC_RELAXED);return;}
 __atomic_store_n(&publish_pending,0,__ATOMIC_RELAXED);
 number(&p,"rows=",last.rows);number(&p," hidden=",last.hidden);number(&p," unknown=",last.unknown);
 number(&p," control=",last.control);number(&p," runs=",(int)last.runs);
 Dvar_SetFromStringByName("ub_maps_presence",text);
 Dvar_SetFromStringByName("ub_maps_hidden",last.names);
}
/* The rows as UI_LoadMaps left them, and one probe of each. */
static void capture(void){
 int n=row_count(),control=0;
 table.valid=0;table.count=n;
 if(!n)return;
 for(int i=0;i<n;++i){
  U8*r=row(i);U32 k=0;
  for(;k<ROW_NAME_BYTES-1&&r[ROW_NAME+k];++k)table.name[i][k]=(char)r[ROW_NAME+k];
  table.name[i][k]=0;table.pack[i]=*word(r+ROW_PACK);table.state[i]=UNKNOWN;
 }
 if(map_fs_enter()){
  for(int i=0;i<n;++i){
   if(custom_row(table.name[i]))continue;
   if(!table.pack[i]){if(!control){control=1;table.state[i]=map_zone_state(table.name[i]);}else table.state[i]=PRESENT;continue;}
   table.state[i]=map_zone_state(table.name[i]);
  }
  map_fs_leave();
 }
 table.valid=1;
}
/* Writes the marks from the captured rows. Rows are put back first, so it can run any number of times. */
void map_presence_apply(void){
 int n=row_count(),hide[ROWS],hidden=0,unknown=0,control=1,seen_control=0,shown=0;
 if(!table.valid||n!=table.count)return;
 for(int i=0;i<n;++i)if(!same_name((const char*)row(i)+ROW_NAME,table.name[i]))return;
 if(map_fs_enter()){
  for(int i=0;i<n;++i)if(table.state[i]==UNKNOWN&&!custom_row(table.name[i]))table.state[i]=map_zone_state(table.name[i]);
  map_fs_leave();
 }
 for(int i=0;i<n;++i){
  hide[i]=0;
  if(custom_row(table.name[i])){hide[i]=cm_listed(1)<=0;continue;}
  if(!table.pack[i]){if(!seen_control){seen_control=1;control=table.state[i]==PRESENT;}continue;}
  if(table.state[i]==ABSENT)hide[i]=1;else if(table.state[i]==UNKNOWN)++unknown;
 }
 /* The control failed: every answer is in doubt. The Custom Maps pin does not come from a probe and keeps its own. */
 if(!control)for(int i=0;i<n;++i)if(!custom_row(table.name[i]))hide[i]=0;
 for(int i=0;i<n;++i)hidden+=hide[i];
 if(hidden==n){for(int i=0;i<n;++i)hide[i]=0;hidden=0;}
 last.names[0]=0;
 for(int i=0;i<n;++i){
  *word(row(i)+ROW_PACK)=hide[i]?MAP_ABSENT_PACK:table.pack[i];
  if(!hide[i]){++shown;continue;}
  U32 used=length_of(last.names),add=length_of(table.name[i]);
  if(used+add+2<sizeof(last.names)){char*p=last.names+used;if(used)*p++=',';for(const char*s=table.name[i];*s;)*p++=*s++;*p=0;}
 }
 *word(native_map_list+LIST_SHOWN)=shown;
 last.rows=n;last.hidden=hidden;last.unknown=unknown;last.control=control;++last.runs;
 publish();
}
int map_presence_absent(const char*name){
 int n=row_count();
 if(!name||!*name)return 0;
 for(int i=0;i<n;++i)if(same_name((const char*)row(i)+ROW_NAME,name))return *word(row(i)+ROW_PACK)==MAP_ABSENT_PACK;
 return 0;
}
/* From the main thread only: publishes what a mark made on another thread could not. */
void map_presence_frame(void){if(__atomic_load_n(&publish_pending,__ATOMIC_RELAXED))publish();}

/* UI_LoadMaps, entry hook. */
void unc_load_maps(void){
 extern void atlas_detach(void);
 atlas_detach();
 saved_load_maps();
 capture();
 if(Sys_IsMainThread())cm_refresh();        /* the custom map table, so the Custom Maps pin's row has its answer */
 map_presence_apply();
}
/* Content_PlayerHasDLCForMapPackIndex, entry hook: yes to every pack, as since July, but the reserved one. */
int unc_has_map_pack(int index){return index!=MAP_ABSENT_PACK;}
/* Content_PlayerHasDLCForMap, entry hook; IsMapValid is its one caller. */
int unc_map_valid(const char*name){return !map_presence_absent(name);}
/* The Lua DoesPartyHaveDLCForMap, entry hook. The game's own answer is per pack and for the whole party, from a table
   of the retail maps; a map this console itself lacks is a no before that. */
int unc_party_has_map(void*L){
 U8*base=*(U8**)((U8*)L+LUA_BASE),*top=*(U8**)((U8*)L+LUA_TOP);
 if(base<top){
  const char*name=native_hks_tolstring(L,base,0);
  if(name&&map_presence_absent(name)){
   U32*object=(U32*)top;object[0]=0;object[1]=1;          /* the boolean false, as the game's own code pushes it */
   *(U8**)((U8*)L+LUA_TOP)=top+8;
   return 1;
  }
 }
 return saved_party_has_map(L);
}
