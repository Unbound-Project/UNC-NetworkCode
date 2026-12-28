#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stddef.h>
typedef struct{unsigned char*top,*base;}TestLua;
#define LUA_TOP offsetof(TestLua,top)
#define LUA_BASE offsetof(TestLua,base)
#include "map_presence.c"

/* ---- the game and the file system, as far as map_presence.c sees them ---- */
U8 native_map_list[8+32*0x70];
static const char*language_name="English";
static int main_thread=1,custom_listed=-1,refreshes,add_fails,opens,closes;
static char present[40][128];static int present_count;
static char failing[128];static int failing_rc;
static char sd_from[128],sd_to[128];
static char presence_text[128],hidden_text[256];static int publishes;
typedef struct{const char*name;int pack;}Row;
static const Row*load_rows;static int load_count,loads;
static const char*lua_text;static int party_calls;

void FSInitCmdBlock(void*b){assert(b==fs_command);}
int FSAddClient(void*c,int mask){assert(c==fs_client&&mask==-1);return add_fails?-1:0;}
int FSOpenFile(void*c,void*b,const char*path,const char*mode,int*fd,int mask){
 assert(c==fs_client&&b==fs_command&&!strcmp(mode,"r")&&mask==-1&&fs_busy);++opens;
 if(*failing&&!strcmp(path,failing))return failing_rc;
 for(int i=0;i<present_count;++i)if(!strcmp(present[i],path)){*fd=7;return 0;}
 return -6;
}
int FSCloseFile(void*c,void*b,int fd,int mask){assert(fd==7&&mask==-1);++closes;return 0;}
int mm_language(void){return 0;}
const char*mm_language_name(int l){assert(!l);return language_name;}
int mm_stream_override(const char*in,char*out,int cap){assert(cap==640);if(*sd_from&&!strcmp(in,sd_from)){strcpy(out,sd_to);return 2;}strcpy(out,in);return 0;}
void Dvar_SetFromStringByName(const char*k,const char*v){
 assert(main_thread);
 if(!strcmp(k,"ub_maps_presence")){strcpy(presence_text,v);++publishes;}else if(!strcmp(k,"ub_maps_hidden"))strcpy(hidden_text,v);else assert(0);
}
int Sys_IsMainThread(void){return main_thread;}
int cm_refresh(void){assert(main_thread);++refreshes;return 0;}
int cm_listed(int zm){assert(zm==1);return custom_listed;}
void saved_load_maps(void){
 ++loads;memset(native_map_list,0,sizeof(native_map_list));
 *(int*)native_map_list=load_count;*(int*)(native_map_list+4)=load_count;
 for(int i=0;i<load_count&&i<32;++i){U8*r=native_map_list+8+i*0x70;strcpy((char*)r+0x20,load_rows[i].name);*(int*)(r+0x6c)=load_rows[i].pack;}
}
int saved_party_has_map(void*L){(void)L;++party_calls;return 77;}
const char*native_hks_tolstring(void*L,const void*object,U32*length){assert(object==((TestLua*)L)->base&&!length);return lua_text;}

static void files(const char*list){
 present_count=0;
 while(*list){const char*e=strchr(list,' ');size_t n=e?(size_t)(e-list):strlen(list);
  sprintf(present[present_count++],"/vol/content/english/%.*s.ff",(int)n,list);list+=n;if(*list)++list;}
}
static int pack(int i){return *(int*)(native_map_list+8+i*0x70+0x6c);}
static int shown(void){return *(int*)(native_map_list+4);}
static void load(const Row*rows,int n){load_rows=rows;load_count=n;unc_load_maps();}

int main(void){
 static const Row zm[]={{"zm_transit",0},{"zm_nuked",2},{"zm_highrise",3},{"zm_transit_dr",3},{"zm_prison",4},{"zm_buried",5},{"zm_tomb",6}};
 /* 1. Two DLC maps without files: marked, counted, named; the rest untouched */
 files("zm_transit zm_nuked zm_highrise zm_transit_dr zm_tomb");
 load(zm,7);
 assert(loads==1&&refreshes==1&&opens==7&&closes==5&&!fs_busy);
 assert(pack(0)==0&&pack(1)==2&&pack(2)==3&&pack(3)==3&&pack(4)==15&&pack(5)==15&&pack(6)==6&&shown()==5&&*(int*)native_map_list==7);
 assert(!strcmp(presence_text,"rows=7 hidden=2 unknown=0 control=1 runs=1")&&!strcmp(hidden_text,"zm_prison,zm_buried"));
 assert(!unc_has_map_pack(15)&&unc_has_map_pack(0)&&unc_has_map_pack(4)&&unc_has_map_pack(8)&&unc_has_map_pack(-1));
 assert(!unc_map_valid("zm_prison")&&!unc_map_valid("ZM_Buried")&&unc_map_valid("zm_tomb")&&unc_map_valid("zm_transit"));
 assert(unc_map_valid("zm_octagonal")&&unc_map_valid("")&&unc_map_valid(0));          /* a name the table does not hold stays valid */
 /* the marks are written from the captured rows: any number of times, the same result, no new probe */
 opens=0;map_presence_apply();map_presence_apply();
 assert(!opens&&pack(4)==15&&pack(5)==15&&pack(1)==2&&shown()==5&&!strcmp(hidden_text,"zm_prison,zm_buried"));
 /* 2. The game found a DLC package and ran UI_LoadMaps again: the rows are read anew */
 files("zm_transit zm_nuked zm_highrise zm_transit_dr zm_prison zm_tomb");
 load(zm,7);
 assert(pack(4)==4&&pack(5)==15&&shown()==6&&!strcmp(hidden_text,"zm_buried")&&unc_map_valid("zm_prison"));
 /* 3. The control, the first of the game's own maps, does not open: no answer is trusted */
 files("zm_nuked zm_tomb");
 load(zm,7);
 assert(pack(2)==3&&pack(4)==4&&pack(5)==5&&shown()==7&&!strcmp(presence_text,"rows=7 hidden=0 unknown=0 control=0 runs=5")&&!*hidden_text);
 /* 4. A failure that is not "not found" is "cannot tell": the row stays, and is asked again on a later refresh */
 files("zm_transit zm_nuked zm_highrise zm_transit_dr zm_prison zm_tomb");
 strcpy(failing,"/vol/content/english/zm_prison.ff");failing_rc=-17;
 load(zm,7);
 assert(pack(4)==4&&pack(5)==15&&shown()==6&&strstr(presence_text,"hidden=1 unknown=1 control=1"));
 opens=0;failing_rc=-6;map_presence_apply();
 assert(opens==1&&pack(4)==15&&shown()==5&&!strcmp(hidden_text,"zm_prison,zm_buried"));
 *failing=0;opens=0;map_presence_apply();assert(!opens&&pack(4)==15);       /* an answer, once given, is kept until the next UI_LoadMaps */
 /* 5. Nothing is hidden when that would hide every row */
 {static const Row dlc[]={{"zm_prison",4},{"zm_buried",5}};files("");load(dlc,2);assert(pack(0)==4&&pack(1)==5&&shown()==2);}
 /* 6. The game's own maps are never hidden, whatever the file system says about the others */
 {static const Row mp[]={{"mp_la",0},{"mp_raid",0},{"mp_nuketown_2020",1},{"mp_downhill",3},{"mp_studio",4}};
  files("mp_la mp_studio");load(mp,5);
  assert(pack(0)==0&&pack(1)==0&&pack(2)==15&&pack(3)==15&&pack(4)==4&&shown()==3&&!strcmp(hidden_text,"mp_nuketown_2020,mp_downhill"));}
 /* 7. The Custom Maps pin: a row with no zone, there while a custom Zombies map is listed */
 {static const Row custom[]={{"zm_transit",0},{"zm_custom",0},{"zm_tomb",6}};
  files("zm_transit zm_tomb");custom_listed=-1;opens=0;load(custom,3);
  assert(opens==2&&pack(1)==15&&shown()==2&&!strcmp(hidden_text,"zm_custom")&&!unc_map_valid("zm_custom"));
  custom_listed=0;map_presence_apply();assert(pack(1)==15);
  custom_listed=2;map_presence_apply();assert(pack(1)==0&&shown()==3&&!*hidden_text&&unc_map_valid("zm_custom"));
  files("zm_tomb");custom_listed=0;load(custom,3);assert(pack(1)==15&&pack(2)==6&&strstr(presence_text,"hidden=1 unknown=0 control=0"));}
 /* 8. Files are found where the game finds them: through the stream override (SD content, DLC), then as written */
 files("zm_transit zm_nuked zm_highrise zm_transit_dr zm_prison zm_tomb");present_count--;      /* zm_tomb is not in the content folder */
 strcpy(sd_from,"/vol/content/english/zm_tomb.ff");strcpy(sd_to,"/vol/external01/unbound/content/english/zm_tomb.ff");
 load(zm,7);assert(pack(6)==15);
 strcpy(present[present_count++],sd_to);load(zm,7);assert(pack(6)==6&&pack(5)==15);
 strcpy(sd_to,"/vol/aoc/gone/zm_tomb.ff");strcpy(present[present_count-1],"/vol/content/english/zm_tomb.ff");load(zm,7);assert(pack(6)==6);
 *sd_from=0;
 /* 9. The language folder is the game's; with no language nothing can be told and nothing is hidden */
 present_count=0;
 {static const char*const french[]={"zm_transit","zm_nuked","zm_highrise","zm_transit_dr","zm_tomb"};
  for(int i=0;i<5;++i)sprintf(present[present_count++],"/vol/content/french/%s.ff",french[i]);}
 language_name="French";load(zm,7);assert(pack(4)==15&&pack(5)==15&&pack(6)==6&&shown()==5);
 language_name="";load(zm,7);assert(shown()==7&&strstr(presence_text,"hidden=0 unknown=6 control=0"));
 language_name="Fr3nch";load(zm,7);assert(shown()==7);
 language_name="English";
 /* 10. Off the main thread: no custom map read, no dvar; the next main-thread frame publishes */
 files("zm_transit zm_nuked zm_highrise zm_transit_dr zm_tomb");
 {int before=publishes,r=refreshes;main_thread=0;load(zm,7);
  assert(pack(4)==15&&pack(5)==15&&publishes==before&&refreshes==r);
  main_thread=1;map_presence_frame();assert(publishes==before+1&&!strcmp(hidden_text,"zm_prison,zm_buried"));
  map_presence_frame();assert(publishes==before+1);}
 /* 11. The file-system client is held by someone else: nothing can be told now; told on the next refresh */
 assert(map_fs_enter()&&!map_fs_enter());
 load(zm,7);assert(shown()==7&&strstr(presence_text,"control=0"));
 map_presence_apply();assert(shown()==7);
 map_fs_leave();map_presence_apply();assert(pack(4)==15&&pack(5)==15&&shown()==5);
 /* 12. A count the list cannot hold: left alone */
 {load(zm,0);assert(*(int*)native_map_list==0);
  load_count=7;saved_load_maps();*(int*)native_map_list=33;map_presence_apply();assert(pack(4)==4);}
 /* 13. The rows changed under the captured copy: left alone */
 load(zm,7);strcpy((char*)native_map_list+8+4*0x70+0x20,"zm_other");*(int*)(native_map_list+8+4*0x70+0x6c)=4;
 map_presence_apply();assert(pack(4)==4);
 /* 14. DoesPartyHaveDLCForMap: false for a map marked absent, else the game's own answer */
 load(zm,7);
 {U8 stack[32]={0};TestLua L={stack+8,stack};
  lua_text="zm_prison";assert(unc_party_has_map(&L)==1&&!party_calls&&L.top==stack+16&&((U32*)stack)[2]==0&&((U32*)stack)[3]==1);
  L.top=stack+8;lua_text="zm_tomb";assert(unc_party_has_map(&L)==77&&party_calls==1&&L.top==stack+8);
  lua_text="zm_octagonal";assert(unc_party_has_map(&L)==77&&party_calls==2);
  lua_text=0;assert(unc_party_has_map(&L)==77&&party_calls==3);
  L.top=stack;lua_text="zm_prison";assert(unc_party_has_map(&L)==77&&party_calls==4);}        /* called with no argument */
 /* 15. Paths: the language token anywhere, nothing above the content folder */
 present_count=0;strcpy(present[present_count++],"/vol/content/sound/zmb_x.english.sabs");strcpy(present[present_count++],"/vol/content/zm_x.ipak");
 assert(map_fs_enter());
 assert(map_file_state("sound/zmb_x.@lang.sabs")==1&&map_file_state("zm_x.ipak")==1&&map_file_state("zm_y.ipak")==0);
 assert(map_file_state("../zm_x.ipak")==-1&&map_file_state("/zm_x.ipak")==-1&&map_file_state("")==-1&&map_file_state(0)==-1);
 assert(map_zone_state("zm_x")==0&&map_zone_state("ZM_X")==-1&&map_zone_state("")==-1&&map_zone_state("zm_../x")==-1);
 map_fs_leave();
 /* 16. No file-system client: nothing can be told */
 fs_ready=0;add_fails=1;assert(!map_fs_enter()&&!fs_busy);add_fails=0;assert(map_fs_enter());map_fs_leave();
 puts("PASS: absent maps are marked with the reserved pack and nothing else changes; the game's own maps, an untrusted control, a failure that is not 'not found', an empty result and the Custom Maps pin's row each keep their rule; IsMapValid and DoesPartyHaveDLCForMap follow the marks");
 return 0;
}

void atlas_detach(void){}
