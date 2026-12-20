/* F111: a console whose scripts do not register exactly the PC's fields keeps the map's PC table as the wire layout
 * (zm_force). The census is the PC table registered natively, then changed the way a converted map's scripts differ. */
static U32 census_raw(void){hash_thread=OSGetCurrentThread();U32 crc=saved_clientfield_hash(&census);hash_thread=0;memcpy(census_before,census_data,sizeof(census_data));return crc;}
static const char*census_name(const U8*f){return SL_ConvertToString(*(const unsigned short*)(f+12));}
static void census_drop(const char*name,U32 g){
 CafeFieldSet*set=&census.sets[g];U32 i=0;for(;i<set->count;++i)if(!strcmp(census_name(set->fields[i]),name))break;
 assert(i<set->count);for(;i+1<set->count;++i)set->fields[i]=set->fields[i+1];--set->count;
}
static U8*census_add(const char*name,U32 g,U32 bits){
 assert(census_count+100<512&&census_count<ZM_MAX_FIELDS);U8*f=(U8*)census_data[census_count];names[100+census_count]=name;
 *(unsigned short*)(f+12)=(unsigned short)(100+census_count++);*(U32*)(f+48)=bits;*(U32*)(f+32)=zm_mask(bits);f[44]=0;*(U32*)(f+16)=census_net[g][1];
 CafeFieldSet*set=&census.sets[g];assert(set->count<CF_CAPACITY);set->fields[set->count++]=f;return f;
}
static void census_resize(const char*name,U32 bits){U8*f=census_find(name);assert(f&&f[44]+bits<=32);*(U32*)(f+48)=bits;*(U32*)(f+32)=zm_mask(bits)<<f[44];}
static U32 census_slot(U32 g,const U8*f){U32 slot=0;while(slot<8&&census_net[g][slot*2+1]!=word(f,16))++slot;assert(slot<8);return slot;}
/* Every field this console shares with the table sits at the table's position; none of its own overlaps a table field. */
static void forced_verify(const ZmProfile*p,int host,const char*reserved){
 U32 used[12][8]={{0}};
 for(U32 i=0;i<p->count;++i){const ZmWire*d=p->fields+i;assert(!(used[d->group][d->slot]&d->mask));used[d->group][d->slot]|=d->mask;}
 for(U32 g=0;g<12;++g){U32 group=g==3?4:g,own[8]={0};
  for(U32 j=0;j<census.sets[g].count;++j){U8*f=census.sets[g].fields[j];const char*n=census_name(f);const ZmWire*d=0;
   for(U32 i=0;i<p->count;++i)if(p->fields[i].group==group&&!strcmp(p->fields[i].name,n))d=p->fields+i;
   U32 slot=census_slot(g,f),mask=word(f,32);
   assert(mask==(zm_mask(word(f,48))<<f[44])&&f[44]+word(f,48)<=32&&slot<census.sets[g].net_count);
   if(d&&!(reserved&&!strcmp(n,reserved))){assert(slot==d->slot&&f[44]==d->shift&&!(mask&~d->mask));}
   else assert(!(used[group][slot]&mask));
   assert(!(own[slot]&mask));own[slot]|=mask;
  }
 }
 (void)host;
 for(U32 i=0;i<census_count;++i){U8*a=(U8*)census_data[i],*b=(U8*)census_before[i];for(U32 j=0;j<64;++j)if(!(j>=16&&j<20)&&!(j>=32&&j<36)&&j!=44)assert(a[j]==b[j]);}
}
static void test_zm_forced(void){
 extern int test_host_scope;U32 out=0;const ZmProfile*p=0;
 for(U32 k=0;k<sizeof(zm_profiles)/sizeof(*zm_profiles);++k)if(!strcmp(zm_profiles[k].label,"zm_prison/zclassic/prison"))p=zm_profiles+k;
 assert(p);
 for(int host=0;host<2;++host){
  active=!host;stage=2;session_modes=host?18:16;host_request=host?"1":"0";server=host;test_host_scope=host;clientfield_server_hash=host?0:p->crc;
  test_map=host?"zm_prison":"";test_type=host?"zclassic":"";test_place=host?"prison":"";
  /* one PC field not registered here, one narrower here, one field of this console's own */
  census_init(p,host,1);census_drop("fog_stage",0);census_resize("quest_state3",2);census_add("zzz_wiiu_only",0,3);
  U32 raw=census_raw();
  int okay=zm_clientfield_layout(&census,raw,&out);if(!okay)fprintf(stderr,"FORCED FAILED host=%d detail=%s\n",host,zm_layout_detail);
  assert(okay&&out==p->crc&&!strcmp(zm_layout_status,"pc_forced")&&!strcmp(zm_layout_detail,p->label));
  assert(zm_missing==1&&zm_extra==1&&zm_resized==1&&strstr(zm_diff[0],"-fog_stage")&&strstr(zm_diff[0],"~quest_state3")&&strstr(zm_diff[0],"+zzz_wiiu_only"));
  forced_verify(p,host,0);
  /* again: the same answer, and no descriptor moves */
  U32 after[ZM_MAX_FIELDS][16];memcpy(after,census_data,sizeof(after));
  assert(zm_clientfield_layout(&census,raw,&out)&&out==p->crc&&!memcmp(after,census_data,sizeof(after)));
  /* wider here than in the table: the table's position stays unused, the field keeps its own bits elsewhere */
  census_init(p,host,1);census_resize("dryer_stage",4);raw=census_raw();
  assert(zm_clientfield_layout(&census,raw,&out)&&out==p->crc&&!strcmp(zm_layout_status,"pc_forced"));
  assert(zm_missing==0&&zm_extra==1&&zm_resized==1&&strstr(zm_diff[0],"!dryer_stage")&&!strstr(zm_diff[0],"+"));
  forced_verify(p,host,"dryer_stage");
  /* no room for a field of this console's own: nothing is committed */
  census_init(p,host,1);census_drop("fog_stage",0);census_add("zzz_wiiu_only",11,32);raw=census_raw();
  assert(!zm_clientfield_layout(&census,raw,&out)&&!strcmp(zm_layout_detail,"native_word_capacity")&&!memcmp(census_before,census_data,sizeof(census_data)));
 }
 /* every captured table (Tranzit, Nuketown, Die Rise, Mob of the Dead, Buried, Origins; every mode): one of its fields not
    registered here and one field of this console's own, as host by the map's label and as client by the host's hash */
 U32 tables=0;
 for(U32 k=0;k<sizeof(zm_profiles)/sizeof(*zm_profiles);++k){const ZmProfile*q=zm_profiles+k;
  static char label[3][64];U32 part=0,at=0;for(const char*c=q->label;*c;++c){if(*c=='/'){label[part][at]=0;++part;at=0;assert(part<3);}else{assert(at<63);label[part][at++]=*c;}}
  label[part][at]=0;assert(part==2);
  const ZmWire*gone=0;for(U32 i=0;i<q->count&&!gone;++i)if(!zm_optional(q->fields+i))gone=q->fields+i;
  assert(gone);
  for(int host=0;host<2;++host){
   active=!host;stage=2;session_modes=host?18:16;host_request=host?"1":"0";server=host;test_host_scope=host;clientfield_server_hash=host?0:q->crc;
   test_map=host?label[0]:"";test_type=host?label[1]:"";test_place=host?label[2]:"";
   census_init(q,host,1);census_drop(gone->name,gone->group==4&&!host?3:gone->group);census_add("zzz_wiiu_only",11,1);
   U32 raw=census_raw();int okay=zm_clientfield_layout(&census,raw,&out);
   if(!okay)fprintf(stderr,"FORCED FAILED %s host=%d detail=%s\n",q->label,host,zm_layout_detail);
   assert(okay&&out==q->crc&&!strcmp(zm_layout_status,"pc_forced")&&zm_missing==1&&zm_extra==1&&!zm_resized);
   forced_verify(q,host,0);
  }
  ++tables;
 }
 assert(tables==sizeof(zm_profiles)/sizeof(*zm_profiles));
 /* a host: the table is found by map and gametype alone when they leave one table, never by map alone */
 active=0;stage=2;session_modes=18;host_request="1";server=1;test_host_scope=1;clientfield_server_hash=0;
 test_map="ZM_Prison";test_type="zclassic";test_place="";
 census_init(p,1,1);census_drop("fog_stage",0);U32 raw=census_raw();
 assert(zm_clientfield_layout(&census,raw,&out)&&out==p->crc&&!strcmp(zm_layout_status,"pc_forced")&&zm_missing==1&&!zm_extra&&!zm_resized);
 test_map="zm_transit";test_type="zstandard";
 census_init(p,1,1);census_drop("fog_stage",0);raw=census_raw();
 assert(!zm_clientfield_layout(&census,raw,&out)&&!strcmp(zm_layout_status,"unmapped")&&!memcmp(census_before,census_data,sizeof(census_data)));
 test_map="";test_type="";
 census_init(p,1,1);census_drop("fog_stage",0);raw=census_raw();
 assert(!zm_clientfield_layout(&census,raw,&out)&&!strcmp(zm_layout_detail,"no_matching_pc_schema")&&!zm_missing&&!zm_diff[0][0]);
 /* an exact match is still the plain table, with nothing to report */
 test_map="zm_prison";test_type="zclassic";test_place="prison";
 census_init(p,1,1);raw=census_raw();
 assert(zm_clientfield_layout(&census,raw,&out)&&out==p->crc&&!strcmp(zm_layout_status,"pc_table")&&!zm_missing&&!zm_extra&&!zm_resized&&!zm_diff[0][0]);
 /* a client whose host names a hash no table has is refused as before */
 active=1;server=0;test_host_scope=0;host_request="0";session_modes=16;clientfield_server_hash=p->crc^1;
 census_init(p,0,1);census_drop("fog_stage",0);raw=census_raw();
 assert(!zm_clientfield_layout(&census,raw,&out)&&!memcmp(census_before,census_data,sizeof(census_data)));
 zm_publish_diff();
 test_map=test_type=test_place="";session_modes=0;active=0;server=0;clientfield_server_hash=0;
 puts("PASS: F111 client fields matched to the PC table by set and name: a missing, a narrower, a wider and an own field, as host (by map label) and as client (by the host's hash), idempotent, atomic on no room, exact matches and unknown hashes as before");
}
