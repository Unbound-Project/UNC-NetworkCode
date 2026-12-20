/* PC source: case-insensitive sorting, first-fit allocation into 32-bit words.
 * Preserve Cafe callbacks and use native word offsets, never PC offsets. */
typedef struct {const char*name;U32 group,bits,type,shift,mask,min,max,reserved;} ZmField;
#include "zm_clientfield_town.inc"
/* F101: the sets hold 160 fields and live after the game's own block (cf_capacity.py). The first 0x48ac bytes keep
 * the game's layout: the finished flag, the 12 stock sets (no longer used), the hash, and what follows it. */
#include "cf_capacity.h"
typedef struct {U32 count;U8*fields[CF_CAPACITY];U32 net_count;void*net_fields;} CafeFieldSet;
typedef struct {U32 finished;U8 stock_sets[0x1890];U32 hash;U8 after_hash[CF_RECORDS-0x1898];U32 unused;CafeFieldSet sets[CF_SETS];} CafeFieldSystem;
#if __SIZEOF_POINTER__ == 4
_Static_assert(sizeof(CafeFieldSet)==CF_STRIDE,"Cafe field-set stride");
_Static_assert(__builtin_offsetof(CafeFieldSystem,hash)==0x1894,"Cafe hash offset");
_Static_assert(__builtin_offsetof(CafeFieldSystem,sets)==CF_RECORDS+4&&sizeof(CafeFieldSystem)==CF_BLOCK_BYTES,"Cafe field sets after the stock block");
#endif
typedef struct {const char*name;U32 group,bits,type,min,max,slot,shift,mask;} ZmWire;
typedef struct {const ZmWire*fields;U32 count,crc;const char*label;} ZmProfile;
#include "zm_catalog.inc"
#define ZM_MAX_FIELDS 384
#define ZM_MAX_WORDS 8
typedef struct {ZmWire wire;U8*native;} ZmPlan;
static ZmPlan zm_plan[ZM_MAX_FIELDS];
static U32 zm_plan_count,zm_reserved,zm_selected_crc;
static const char*zm_layout_status="unmapped",*zm_layout_detail="";
static int zm_name_cmp(const char*a,const char*b){
 for(;;++a,++b){U32 x=(U8)*a,y=(U8)*b;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return x<y?-1:1;if(!x)return 0;}
}
static int zm_name_eq(const char*a,const char*b){return !zm_name_cmp(a,b);}
static U32 zm_mask(U32 bits){return bits==32?0xffffffffu:(1u<<bits)-1u;}
static U32 zm_wire_crc(U32 crc,const ZmWire*f){
 U32 n=0;while(f->name[n])++n;crc=Com_BlockChecksumKey32(f->name,n,crc);crc=le_crc(crc,f->bits);crc=le_crc(crc,f->type);
 if(f->type==1){crc=le_crc(crc,f->min);crc=le_crc(crc,f->max);}return le_crc(crc,f->type);
}
static int zm_optional(const ZmWire*f){
 return f->type==0&&((f->group==1&&f->bits==1&&zm_name_eq(f->name,"zombie_gut_explosion"))||
 (f->group==6&&f->bits==4&&zm_name_eq(f->name,"equipment_activated"))||
 (f->group==11&&f->bits==1&&(zm_name_eq(f->name,"zbarrier_leave_sounds")||zm_name_eq(f->name,"zbarrier_show_sounds"))));
}
static int zm_collect(CafeFieldSystem*s,U32 expected,U8**extra){
 U32 crc=0;zm_plan_count=0;*extra=0;
 if(!s||s->finished!=1||(s->sets[3].count&&s->sets[4].count))return 0;
 for(U32 g=0;g<12;++g){CafeFieldSet*set=&s->sets[g];if(set->count>CF_CAPACITY||set->net_count>ZM_MAX_WORDS)return 0;
  for(U32 i=0;i<set->count;++i){
   U8*f=set->fields[i];if(!f||zm_plan_count>=ZM_MAX_FIELDS)return 0;
   const char*n=SL_ConvertToString(*(unsigned short*)(f+12));if(!n||!*n)return 0;
   ZmWire d={n,g==3?4:g,word(f,48),word(f,20),word(f,24),word(f,28),0,f[44],word(f,32)};
   if(!d.bits||d.bits>32||d.type>1||d.shift>32-d.bits||d.mask!=(zm_mask(d.bits)<<d.shift))return 0;
   if(i&&zm_name_cmp(SL_ConvertToString(*(unsigned short*)(set->fields[i-1]+12)),n)>=0)return 0;
   crc=zm_wire_crc(crc,&d);
   if(g==5&&zm_name_eq(n,"dive2nuke_visionset")){if(*extra||d.bits!=1||d.type!=0)return 0;*extra=f;continue;}
   zm_plan[zm_plan_count++]=(ZmPlan){d,f};
  }
 }
 return zm_plan_count&&crc==expected;
}
static int zm_same(const ZmWire*a,const ZmWire*b){
 return a->group==b->group&&zm_name_eq(a->name,b->name)&&a->bits==b->bits&&a->type==b->type&&
 (a->type!=1||(a->min==b->min&&a->max==b->max));
}
static int zm_profile_matches(const ZmProfile*p){
 U32 matched=0;
 for(U32 i=0;i<p->count;++i){const ZmWire*d=p->fields+i;U32 j=0;
  for(;j<zm_plan_count;++j)if(d->group==zm_plan[j].wire.group&&zm_name_eq(d->name,zm_plan[j].wire.name))break;
  if(j==zm_plan_count){if(!zm_optional(d))return 0;}
  else {if(!zm_same(d,&zm_plan[j].wire))return 0;++matched;}
 }
 return matched==zm_plan_count;
}
static U32 zm_plan_crc(void){U32 crc=0;for(U32 i=0;i<zm_plan_count;++i)crc=zm_wire_crc(crc,&zm_plan[i].wire);return crc;}
static void zm_sort(void){
 for(U32 i=1;i<zm_plan_count;++i){ZmPlan x=zm_plan[i];U32 j=i;
  while(j&&(zm_plan[j-1].wire.group>x.wire.group||(zm_plan[j-1].wire.group==x.wire.group&&zm_name_cmp(zm_plan[j-1].wire.name,x.wire.name)>0))){zm_plan[j]=zm_plan[j-1];--j;}zm_plan[j]=x;}
}
static U32 zm_native_group(CafeFieldSystem*s,U32 g){return g==4&&s->sets[3].count?3:g;}
static int zm_allocate(CafeFieldSystem*s,U8*extra){
 U32 used[12][ZM_MAX_WORDS]={{0}},extra_slot=0,extra_bit=0,have_extra=!extra;
 for(U32 i=0;i<zm_plan_count;++i){ZmWire*d=&zm_plan[i].wire;CafeFieldSet*set=&s->sets[zm_native_group(s,d->group)];
  if(!set->net_fields||!set->net_count||set->net_count>ZM_MAX_WORDS)return 0;
  U32 slot=0;while(slot<set->net_count&&used[d->group][slot]+d->bits>32)++slot;if(slot==set->net_count)return 0;
  d->slot=slot;d->shift=used[d->group][slot];d->mask=zm_mask(d->bits)<<d->shift;used[d->group][slot]+=d->bits;
 }
 if(extra){CafeFieldSet*set=&s->sets[5];if(!set->net_fields||!set->net_count)return 0;
  for(U32 slot=0;slot<set->net_count;++slot)if(used[5][slot]<32){extra_slot=slot;extra_bit=31;have_extra=1;break;}}
 if(!have_extra)return 0;
 /* Atomic plan: no failure after any descriptor is modified. */
 for(U32 i=0;i<zm_plan_count;++i){ZmPlan*p=zm_plan+i;if(!p->native)continue;
  CafeFieldSet*set=&s->sets[zm_native_group(s,p->wire.group)];U32*net=set->net_fields;
  /* F111: a field narrower here than in the PC table keeps its own width at the PC position (zm_force). With equal
     widths, as in every exact match, this is the table's mask. */
  U32 own=word(p->native,48),mask=own<p->wire.bits?zm_mask(own)<<p->wire.shift:p->wire.mask;
  *(U32*)(p->native+16)=net[p->wire.slot*2+1];p->native[44]=(U8)p->wire.shift;*(U32*)(p->native+32)=mask;}
 if(extra){U32*net=s->sets[5].net_fields;*(U32*)(extra+16)=net[extra_slot*2+1];extra[44]=(U8)extra_bit;*(U32*)(extra+32)=1u<<extra_bit;}
 return 1;
}

/* F111: the fields registered here are not exactly a captured PC table: a converted map whose scripts register a field
   more or less than the PC's, or one of another size (seen on a console with Mob of the Dead: no_matching_pc_schema).
   Refusing left every cross-play peer of that map with EXE_CLIENT_FIELD_MISMATCH, in both directions. The map's PC
   table is now kept as the wire layout and this console's fields are matched to it by set and name:
     in both, same type, not wider here   the PC position; a size or range that differs is counted (~name)
     in both, wider here or another type  the PC position stays unused and the field is placed as one of ours (!name)
     in the PC table only                 its bits stay reserved: nothing here writes or reads them (-name)
     here only                            placed after the PC fields, first fit; a PC peer ignores those bits (+name)
   The hash shown to peers is the PC table's. zm_allocate commits nothing unless every field fits. The differences are
   counted and named in the support log (ub_cf_zm_counts, ub_cf_zm_diff_0..3) so the scripts can be brought in line. */
static U32 zm_missing,zm_extra,zm_resized;
static char zm_diff[4][120];
static void zm_diff_reset(void){zm_missing=zm_extra=zm_resized=0;for(U32 k=0;k<4;++k)zm_diff[k][0]=0;}
static void zm_note(char mark,const char*name){
 U32 n=0;while(name[n])++n;
 for(U32 k=0;k<4;++k){U32 used=0;while(zm_diff[k][used])++used;
  if(used+n+3>sizeof(zm_diff[k]))continue;
  char*p=zm_diff[k]+used;if(used)*p++=';';*p++=mark;for(U32 i=0;i<n;++i)*p++=name[i];*p=0;return;}
}
static int zm_in_table(const ZmProfile*p,const ZmWire*w){
 for(U32 i=0;i<p->count;++i)if(p->fields[i].group==w->group&&zm_name_eq(p->fields[i].name,w->name))return 1;
 return 0;
}
static int zm_force(CafeFieldSystem*s,const ZmProfile*p,U8*extra){
 static ZmPlan forced[ZM_MAX_FIELDS];static U8 taken[ZM_MAX_FIELDS];
 U32 n=0,native=zm_plan_count,crc=0;
 zm_layout_detail="pc_table_order";
 if(p->count>ZM_MAX_FIELDS)return 0;
 for(U32 j=0;j<native;++j)taken[j]=0;
 for(U32 i=0;i<p->count;++i){const ZmWire*d=p->fields+i;U32 j=0;
  for(;j<native;++j)if(!taken[j]&&d->group==zm_plan[j].wire.group&&zm_name_eq(d->name,zm_plan[j].wire.name))break;
  const ZmWire*own=j<native?&zm_plan[j].wire:0;
  int fits=own&&own->type==d->type&&own->bits<=d->bits;
  if(own&&!zm_same(d,own)){++zm_resized;zm_note(fits?'~':'!',d->name);}
  else if(!own&&!zm_optional(d)){++zm_missing;zm_note('-',d->name);}
  if(fits)taken[j]=1;
  forced[n++]=(ZmPlan){*d,fits?zm_plan[j].native:0};crc=zm_wire_crc(crc,d);
 }
 /* The table must be in the PC's own order (set, then name): its first-fit positions depend on that order. */
 if(crc!=p->crc)return 0;
 for(U32 j=0;j<native;++j)if(!taken[j]){
  if(n>=ZM_MAX_FIELDS)return 0;
  forced[n++]=zm_plan[j];++zm_extra;
  if(!zm_in_table(p,&zm_plan[j].wire))zm_note('+',zm_plan[j].wire.name);
 }
 zm_reserved=0;for(U32 i=0;i<n;++i){zm_plan[i]=forced[i];if(!forced[i].native)++zm_reserved;}
 zm_plan_count=n;
 if(!zm_allocate(s,extra)){zm_layout_detail="native_word_capacity";return 0;}
 return 1;
}
/* The PC table of the map being hosted, by its name: "map/gametype/start location" as generate_zm_catalog.py labels
   them. Without a start location, the map and gametype must leave one table only. */
static const char*zm_dvar(const char*name){void*d=Dvar_FindVar(name);const char*s=d?Dvar_GetString(d):0;return s?s:"";}
static const char*zm_label_part(const char*label,const char*part){
 for(;*part;++label,++part){U32 x=(U8)*label,y=(U8)*part;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return 0;}
 return label;
}
static const ZmProfile*zm_labelled(void){
 const char*map=zm_dvar("mapname"),*type=zm_dvar("g_gametype"),*place=zm_dvar("ui_zm_mapstartlocation");
 if(!*map)map=zm_dvar("ui_mapname");
 if(!*type)type=zm_dvar("ui_gametype");
 if(!*map||!*type)return 0;
 const ZmProfile*only=0;U32 tables=0;
 for(U32 k=0;k<sizeof(zm_profiles)/sizeof(*zm_profiles);++k){const ZmProfile*p=zm_profiles+k;
  const char*l=zm_label_part(p->label,map);if(!l||*l!='/')continue;
  l=zm_label_part(l+1,type);if(!l||*l!='/')continue;
  if(*place&&zm_name_eq(l+1,place))return p;
  if(!only||only->crc!=p->crc){only=p;++tables;}
 }
 return tables==1?only:0;
}
static int zm_clientfield_layout(void*system,U32 native_pc_crc,U32*wire_crc){
 zm_layout_status="unmapped";zm_layout_detail="no_matching_pc_schema";zm_reserved=0;zm_selected_crc=0;zm_diff_reset();
 if(!(session_modes&16))return 0;CafeFieldSystem*s=system;U8*extra=0;
 if(!zm_collect(s,native_pc_crc,&extra)){zm_layout_detail="invalid_native_schema";return 0;}
 const ZmProfile*selected=0;U32 wanted=active?clientfield_server_hash:0;
 if(wanted)for(U32 k=0;k<sizeof(zm_profiles)/sizeof(*zm_profiles);++k)if(zm_profiles[k].crc==wanted){
  U32 groups[12]={0};for(U32 i=0;i<zm_profiles[k].count;++i)if(++groups[zm_profiles[k].fields[i].group]>CF_CAPACITY){zm_layout_detail="native_field_limit_160";return 0;}}
 for(U32 k=0;k<sizeof(zm_profiles)/sizeof(*zm_profiles);++k){const ZmProfile*p=zm_profiles+k;
  if(wanted&&p->crc!=wanted)continue;if(!zm_profile_matches(p))continue;
  if(selected&&selected->crc!=p->crc){zm_layout_detail="ambiguous_pc_schema";return 0;}selected=p;}
 if(selected){
  for(U32 i=0;i<selected->count;++i){const ZmWire*d=selected->fields+i;U32 j=0;
   for(;j<zm_plan_count;++j)if(zm_same(d,&zm_plan[j].wire))break;
   if(j==zm_plan_count){if(zm_plan_count>=ZM_MAX_FIELDS)return 0;zm_plan[zm_plan_count++]=(ZmPlan){*d,0};++zm_reserved;}}
  zm_sort();if(zm_plan_crc()!=selected->crc)return 0;
  if(!zm_allocate(s,extra)){zm_layout_detail="native_word_capacity";return 0;}
  zm_selected_crc=*wire_crc=selected->crc;zm_layout_status="pc_table";zm_layout_detail=selected->label;return 1;
 }
 /* F111: no table fits exactly. A client takes the table its host named by hash; a host takes its map's table. */
 {const ZmProfile*table=0;
  if(wanted){for(U32 k=0;k<sizeof(zm_profiles)/sizeof(*zm_profiles);++k)if(zm_profiles[k].crc==wanted){table=zm_profiles+k;break;}}
  else table=zm_labelled();
  if(table){
   U32 groups[12]={0};for(U32 i=0;i<table->count;++i)if(++groups[table->fields[i].group]>CF_CAPACITY){zm_layout_detail="native_field_limit_160";return 0;}
   if(!zm_force(s,table,extra))return 0;
   zm_selected_crc=*wire_crc=table->crc;zm_layout_status="pc_forced";zm_layout_detail=table->label;return 1;
  }
 }
 /* Unknown areas may share the captured script-version differences. Compute
    the complete schema, require the host hash, and only then allocate. Hosts
    without a peer hash require a fully matching captured profile. */
 if(!wanted)return 0;
 static const ZmWire additions[]={
  {"zombie_gut_explosion",1,1,0,0,0,0,0,0},{"equipment_activated",6,4,0,0,0,0,0,0},
  {"zbarrier_leave_sounds",11,1,0,0,0,0,0,0},{"zbarrier_show_sounds",11,1,0,0,0,0,0,0}};
 for(U32 variant=0;variant<16;++variant){
  if(!zm_collect(s,native_pc_crc,&extra))return 0;zm_reserved=0;
  for(U32 k=0;k<4;++k)if(variant&(1u<<k)){U32 j=0;for(;j<zm_plan_count;++j)if(zm_same(&additions[k],&zm_plan[j].wire))break;
   if(j==zm_plan_count){if(zm_plan_count>=ZM_MAX_FIELDS)return 0;zm_plan[zm_plan_count++]=(ZmPlan){additions[k],0};++zm_reserved;}}
  zm_sort();U32 crc=zm_plan_crc();if(crc!=wanted)continue;
  if(!zm_allocate(s,extra)){zm_layout_detail="native_word_capacity";return 0;}
  zm_selected_crc=*wire_crc=crc;zm_layout_status="pc_delta";zm_layout_detail="host_verified_script_delta";return 1;
 }
 return 0;
}
/* The differences zm_force found, for the support log; empty texts when the tables matched. */
static void zm_publish_diff(void){
 char b[64],*p=b;const char*parts[]={"missing="," extra="," resized="};U32 values[]={zm_missing,zm_extra,zm_resized};
 for(U32 i=0;i<3;++i){for(const char*t=parts[i];*t;++t)*p++=*t;char d[12];int n=0;U32 v=values[i];do{d[n++]=(char)('0'+v%10);v/=10;}while(v);while(n)*p++=d[--n];}
 *p=0;Dvar_SetFromStringByName("ub_cf_zm_counts",b);
 char key[]="ub_cf_zm_diff_0";
 for(U32 k=0;k<4;++k){key[14]=(char)('0'+k);Dvar_SetFromStringByName(key,zm_diff[k]);if(zm_diff[k][0])OSReport("[F111 ZM clientfields] %s\n",zm_diff[k]);}
}
