#pragma once
/* CAC item IDs and attachment ordinals belong to a game's local stat tables.
   Convert only transient profile/online-stats scratch buffers. Weapon precache
   IDs, DDL versions, encoded field widths and persistent saves are separate. */
extern int native_weapon_item(const char*),native_item_attachment(int,int);
extern const char* native_item_column(int,int);
extern void Dvar_SetFromStringByName(const char*,const char*);
enum {PROFILE_HAND=1,PROFILE_GEAR=2,PROFILE_WILDCARD=3};
typedef struct {const char *ref;unsigned short attachments;U8 count,role;} ProfilePCItem;
#include "profile_catalog.inc"

static unsigned profile_item(U8*data,U32 bit,unsigned replace,int write){
 unsigned old=0;
 for(unsigned i=0;i<8;++i){
  unsigned pos=384+bit+i,mask=1u<<(pos&7);
  old|=((data[pos>>3]&mask)!=0)<<i;
  if(write)data[pos>>3]=(U8)((data[pos>>3]&~mask)|((replace&(1u<<i))?mask:0));
 }
 return old;
}

static int profile_compare(const char*a,const char*b){
 for(unsigned i=0;i<128;i++){
  unsigned x=(unsigned char)a[i],y=(unsigned char)b[i];
  if(x>='A'&&x<='Z')x+=32;
  if(y>='A'&&y<='Z')y+=32;
  if(x!=y)return x<y?-1:1;
  if(!x)return 0;
 }
 return 1;
}
static unsigned profile_pc_id(const char *ref){
 unsigned lo=0,hi=sizeof(profile_pc_name_order);
 while(lo<hi){
  unsigned mid=(lo+hi)/2,idx=profile_pc_name_order[mid];
  int cmp=profile_compare(ref,profile_pc_items[idx].ref);
  if(cmp==0)return idx;
  if(cmp<0)hi=mid;else lo=mid+1;
 }
 return 0;
}
static int profile_local_role(unsigned id){
 const char *s=native_item_column((int)id,13);
 if(!s||!*s)return 0;
 if(!profile_compare(s,"primary")||!profile_compare(s,"secondary"))return PROFILE_HAND;
 if(!profile_compare(s,"primarygrenade")||!profile_compare(s,"specialgrenade")||
    !profile_compare(s,"equipment")||!profile_compare(s,"equipment2"))return PROFILE_GEAR;
 static const char prefix[]="bonuscard";
 unsigned i=0;while(prefix[i]){
  unsigned c=(unsigned char)s[i];if(c>='A'&&c<='Z')c+=32;
  if(c!=(unsigned char)prefix[i])break;
  ++i;
 }
 if(!prefix[i]&&s[i]>='1'&&s[i]<='7'&&!s[i+1])return PROFILE_WILDCARD;
 return -1;
}
typedef struct {
 U8 seen[256],ids[256],shared[256];
 unsigned changed,conflicts,direction;
 char first[80],conflict[80];
} ProfileItemMap;

static unsigned profile_map_id(ProfileItemMap*m,unsigned id){
 if(id==0||id==255)return id;
 if(m->seen[id])return m->ids[id];
 unsigned mapped=id;
 const char *ref=m->direction?native_item_column((int)id,4):profile_pc_items[id].ref;
 if(ref&&*ref){
  if(m->direction){
   unsigned dest=profile_pc_id(ref);
   if(dest){
    int local_role=profile_local_role(id);
    if(local_role&&local_role!=profile_pc_items[dest].role)mapped=0;
    else{mapped=dest;m->shared[id]=profile_pc_items[dest].role;}
   }
   else if(profile_pc_items[id].ref&&profile_compare(ref,profile_pc_items[id].ref))mapped=0;
  }else if(profile_pc_items[id].role){
   int dest=native_weapon_item(ref);
   const char* back=dest>0&&dest<255?native_item_column(dest,4):0;
   if(back&&!profile_compare(ref,back)){
    int local_role=profile_local_role((unsigned)dest);
    if(local_role&&local_role!=profile_pc_items[id].role)mapped=0;
    else{mapped=(unsigned)dest;m->shared[id]=profile_pc_items[id].role;}
   }
   else{
    const char*same=native_item_column((int)id,4);
    if(same&&*same&&profile_compare(ref,same))mapped=0;
   }
  }else{
   /* A known, non-equippable PC row can occupy the number of a valid Cafe
      weapon. Never turn that number into a different local item. */
   const char*same=native_item_column((int)id,4);
   if(same&&*same&&(profile_compare(ref,same)||profile_local_role(id)>0))mapped=0;
  }
 }
 m->seen[id]=1;m->ids[id]=(U8)mapped;
 return mapped;
}
/* PC GScr_GetLoadoutWeapon reads the six attachment1/2/3 fields. Their
   values are one-based ordinals into the selected weapon's attachment list,
   not CAC item IDs or global attachment enums. Legacy point fields stay put. */
static unsigned profile_attachment(const ProfileItemMap*m,unsigned source,unsigned dest,unsigned ordinal){
 if(!ordinal||ordinal>29||!m->shared[source])return ordinal;
 unsigned pc=m->direction?dest:source,local=m->direction?source:dest;
 const ProfilePCItem*row=profile_pc_items+pc;
 const U8*choices=profile_pc_attachments+row->attachments;
 if(m->direction){
  int attachment=native_item_attachment((int)local,(int)ordinal);
  if(attachment<=0||attachment>=30)return ordinal;
  for(unsigned j=0;j<row->count;++j)if(choices[j]==attachment)return j+1;
  return 0;
 }
 if(ordinal>row->count)return ordinal;
 /* An absent/unloaded local table does not positively identify an incompatible
    ordinal. Keep it, as we do for unrecognized mod or reserved values. */
 if(!native_item_attachment((int)local,1))return ordinal;
 for(unsigned j=1;j<=29;++j){
  int candidate=native_item_attachment((int)local,(int)j);
  if(candidate<=0)break;
  if((unsigned)candidate==choices[ordinal-1])return j;
 }
 return 0;
}
static char*profile_number(char*out,unsigned n){
 char digits[12];unsigned len=0;
 do{digits[len++]=(char)('0'+n%10);n/=10;}while(n);
 while(len)*out++=digits[--len];
 *out=0;return out;
}
static void profile_observe(char*label,unsigned src,unsigned dst,const char*ref){
 char*p=profile_number(label,src);*p++='>';p=profile_number(p,dst);*p++=' ';
 if(ref)for(unsigned i=0;i<48&&ref[i];++i){
  unsigned c=(unsigned char)ref[i];*p++=c>=32&&c<127?(char)c:'?';
 }
 *p=0;
}
static void profile_translate_block(ProfileItemMap*m,U8*data,unsigned base,unsigned classes){
 static const unsigned short offsets[]={0,111,270,289,308,324,340,348,356};
 for(unsigned c=0;c<classes;++c){
  unsigned start=base+c*420;
  for(unsigned s=0;s<sizeof(offsets)/sizeof(*offsets);++s){
   unsigned pos=start+offsets[s],source=profile_item(data,pos,0,0),dest=profile_map_id(m,source);
   unsigned expected=s<2?PROFILE_HAND:s<6?PROFILE_GEAR:PROFILE_WILDCARD;
   if(m->shared[source]&&m->shared[source]!=expected)dest=0;
   if((!m->first[0]&&!c&&!s)||(!m->conflict[0]&&source!=dest&&!dest)){
    const char*ref=0;
    if(source&&source!=255)ref=m->direction?native_item_column((int)source,4):profile_pc_items[source].ref;
    if(!m->first[0]&&!c&&!s)profile_observe(m->first,source,dest,ref);
    if(source!=dest&&!dest&&!m->conflict[0])profile_observe(m->conflict,source,dest,ref);
   }
   if(source!=dest){
    profile_item(data,pos,dest,1);++m->changed;if(!dest)++m->conflicts;
   }
   if(s<2&&dest&&m->shared[source]==PROFILE_HAND){
    for(unsigned a=0;a<3;++a){
     unsigned bit=start+364+s*24+a*8,old=profile_item(data,bit,0,0);
     unsigned remapped=profile_attachment(m,source,dest,old);
     if(old!=remapped){profile_item(data,bit,remapped,1);++m->changed;if(!remapped)++m->conflicts;}
    }
   }
  }
 }
}
static void profile_report(const ProfileItemMap*m){
 char buf[12];
 profile_number(buf,m->changed);Dvar_SetFromStringByName("ub_class_item_changes",buf);
 profile_number(buf,m->conflicts);Dvar_SetFromStringByName("ub_class_item_conflicts",buf);
 Dvar_SetFromStringByName("ub_class_item_primary",m->first);
 Dvar_SetFromStringByName("ub_class_item_conflict",m->conflict);
 Dvar_SetFromStringByName("ub_class_item_direction",m->direction?"WiiU_to_PC":"PC_to_WiiU");
}
static unsigned profile_translate_classes(U8*data,unsigned base_bit,unsigned classes,int to_pc){
 if(!data||!classes||(session_modes&16))return 0;
 ProfileItemMap m={0};m.direction=to_pc!=0;
 profile_translate_block(&m,data,base_bit,classes);profile_report(&m);return m.changed;
}
static void profile_translate_online_classes(U8*data,int to_pc){
 if(!data||(session_modes&16))return;
 ProfileItemMap m={0};m.direction=to_pc!=0;
 profile_translate_block(&m,data,to_pc?361106:356030,10);
 profile_translate_block(&m,data,to_pc?366645:361569,5);
 profile_translate_block(&m,data,to_pc?369441:364365,5);
 profile_report(&m);
}
