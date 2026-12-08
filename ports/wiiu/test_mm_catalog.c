#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "mm_catalog.c"
static MMCatalog c;
static const char *rev="0123456789abcdef";
static int row(int i,int count,const char*id,const char*revision,int trusted){
 char b[1800];int n=snprintf(b,sizeof b,"T6IX1 playlist2 %s %s %d %d\n%s\nTest playlist\ntdm,dom\nmp_nuketown_2020,mp_hydro\nplaylist_tdm",c.nonce,revision,i,count,id);
 return mm_catalog_take(&c,b,n,trusted,100);
}
int main(void){
 for(int count=1;count<=32;++count){
  memset(&c,0,sizeof c);mm_catalog_begin(&c,"",1);
  for(int i=count-1;i>=0;--i){char id[16];snprintf(id,sizeof id,"pool%d",i);assert(row(i,count,id,rev,1)==(i?1:2));if(i)assert(c.count==0);}
  assert(c.count==count&&strcmp(c.revision,rev)==0);
 }
 MMPlaylist pinned=c.rows[0];
 mm_catalog_begin(&c,"",200);assert(row(0,2,"new",rev,0)==0);assert(c.mask==0);
 assert(row(0,2,"new",rev,1)==1);assert(c.count==32);
 assert(row(1,2,"new",rev,1)==0); /* duplicate IDs */
 assert(row(0,2,"changed",rev,1)==0); /* conflicting retransmit */
 assert(row(1,3,"other",rev,1)==0); /* mixed counts */
 assert(row(1,2,"other",rev,1)==2);assert(c.count==2);assert(strcmp(pinned.id,"pool0")==0);
 mm_catalog_begin(&c,rev,201);assert(row(0,1,"new","fedcba9876543210",1)==0);
 char b[1800];int n=snprintf(b,sizeof b,"T6IX1 playlist2 wrong %s 0 1\ntdm\nTeam Deathmatch\ntdm\nmp_hydro",rev);
 assert(mm_catalog_take(&c,b,n,1,1)==0);
 n=snprintf(b,sizeof b,"T6IX1 playlist2 %s %s 0 1\ntdm\nTeam Deathmatch\ntdm\nmp_hydro\nnot_a_stock_icon",c.nonce,rev);
 assert(mm_catalog_take(&c,b,n,1,1)==2);assert(strcmp(c.rows[0].icon,"playlist_tdm")==0);
 const char*bad[]={"tdm,tdm","tdm,","tdm,,dom","TDM","tdm;quit"};
 for(unsigned i=0;i<sizeof bad/sizeof*bad;++i){mm_catalog_begin(&c,"",200+i);n=snprintf(b,sizeof b,"T6IX1 playlist2 %s %s 0 1\ntdm\nTest\n%s\nmp_hydro",c.nonce,rev,bad[i]);assert(!mm_catalog_take(&c,b,n,1,1));}
 mm_catalog_begin(&c,"",300);const char*ids[]={"tdm","ffa","objective","party"};
 for(int i=0;i<4;++i){n=snprintf(b,sizeof b,"T6IX1 playlist %s %s %d\n%s\nTest\ntdm\nmp_hydro",c.nonce,rev,i,ids[i]);assert(mm_catalog_take(&c,b,n,1,1)==(i==3?2:1));}
 assert(c.count==4);assert(mm_catalog_find(&c,"party",rev));assert(!mm_catalog_find(&c,"party","fedcba9876543210"));
 mm_catalog_begin(&c,"",400);memset(b,'a',sizeof b);assert(!mm_catalog_take(&c,b,1601,1,1));b[3]=0;assert(!mm_catalog_take(&c,b,100,1,1));
 char id[16],r[17];assert(mm_join_metadata("",id,r)==0);assert(mm_join_metadata("\\mm\\\\mmrev\\",id,r)==1&&!*id&&!*r);
 assert(mm_join_metadata("\\mm\\custom\\mmrev\\0123456789abcdef",id,r)==1);
 assert(mm_join_metadata("\\mm\\custom",id,r)==-1);assert(mm_join_metadata("\\mm\\zm",id,r)==1);
 assert(mm_join_metadata("\\mm\\tdm",id,r)==1);assert(mm_join_metadata("\\mm\\tdm\\mm\\ffa",id,r)==-1);
 assert(mm_join_metadata("\\mmrev\\0123456789abcdef",id,r)==-1);assert(mm_join_metadata("\\mm\\\\mmrev\\0123456789abcdef",id,r)==-1);
 /* F83: PC's built-in roster, item for item. */
 {MMPlaylist f;assert(!mm_fallback(&f,"custom")&&!mm_fallback(&f,"zm")&&!mm_fallback(&f,""));
  const char*maps="mp_raid,mp_slums,mp_hijacked,mp_express,mp_carrier,mp_drone,mp_meltdown,mp_overflow,mp_nightclub,mp_la,mp_socotra,mp_turbine,mp_village,mp_dockside";
  assert(mm_fallback(&f,"tdm")&&!strcmp(f.id,"tdm")&&!strcmp(f.name,"TEAM DEATHMATCH")&&!strcmp(f.modes,"tdm")&&!strcmp(f.maps,maps)&&!strcmp(f.icon,"playlist_tdm"));
  assert(mm_fallback(&f,"ffa")&&!strcmp(f.name,"FREE-FOR-ALL")&&!strcmp(f.modes,"dm")&&!strcmp(f.maps,maps)&&!strcmp(f.icon,"playlist_generic_01"));
  assert(mm_fallback(&f,"objective")&&!strcmp(f.name,"OBJECTIVE BASED")&&!strcmp(f.modes,"dom,hq,koth,sd,dem,ctf,conf")&&!strcmp(f.icon,"playlist_domination"));
  assert(mm_fallback(&f,"party")&&!strcmp(f.name,"PARTY MODES")&&!strcmp(f.modes,"gun,shrp,oic,sas")&&!strcmp(f.icon,"playlist_party"));
  puts("PASS: F83 built-in roster matches PC s_uncFallback* for tdm, ffa, objective and party only");}
 puts("PASS: catalog counts 1..32, atomic publish, source/nonce/revision, duplicates, malformed CSV, bounds, icons, legacy, immutable copy and join metadata");
}
