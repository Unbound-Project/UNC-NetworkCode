/* Full captured PC schemas; synthesize native packing independently, then
 * verify all common values, word offsets and untouched callback metadata. */
static CafeFieldSystem census;
static U32 census_data[ZM_MAX_FIELDS][16],census_before[ZM_MAX_FIELDS][16],census_net[12][16];
static U32 census_count;
static U8*census_find(const char*name){for(U32 i=0;i<census_count;++i)if(!strcmp(names[100+i],name))return (U8*)census_data[i];return 0;}
static U32 census_init(const ZmProfile*p,int host,int omit){
 memset(&census,0,sizeof(census));memset(census_data,0,sizeof(census_data));census.finished=1;census_count=0;
 for(U32 g=0;g<12;++g){census.sets[g].net_count=g==0?8:g==5?2:1;census.sets[g].net_fields=census_net[g];for(U32 i=0;i<8;++i)census_net[g][2*i+1]=0x200+g*64+i*4;}
 for(U32 i=0;i<p->count+1;++i){
  ZmWire extra={"dive2nuke_visionset",5,1,0,0,0,0,0,0};const ZmWire*d=i==p->count?&extra:p->fields+i;
  if(omit&&zm_optional(d))continue;assert(census_count+100<512);
  U8*f=(U8*)census_data[census_count];names[100+census_count]=d->name;*(unsigned short*)(f+12)=(unsigned short)(100+census_count++);
  *(U32*)f=0x12345678;*(U32*)(f+4)=0x10000123;*(U32*)(f+8)=0xabcdef12;*(U32*)(f+20)=d->type;*(U32*)(f+24)=d->min;*(U32*)(f+28)=d->max;*(U32*)(f+48)=d->bits;
  U32 g=d->group==4&&!host?3:d->group;CafeFieldSet*set=&census.sets[g];assert(set->count<CF_CAPACITY);set->fields[set->count++]=f;
 }
 for(U32 g=0;g<12;++g){CafeFieldSet*set=&census.sets[g];U32 used[8]={0};
  for(U32 i=1;i<set->count;++i)for(U32 j=i;j&&zm_name_cmp(SL_ConvertToString(*(unsigned short*)(set->fields[j-1]+12)),SL_ConvertToString(*(unsigned short*)(set->fields[j]+12)))>0;--j){U8*t=set->fields[j];set->fields[j]=set->fields[j-1];set->fields[j-1]=t;}
  for(U32 i=0;i<set->count;++i){U8*f=set->fields[i];U32 bits=word(f,48),slot=0;while(slot<set->net_count&&used[slot]+bits>32)++slot;assert(slot<set->net_count);
   f[44]=(U8)used[slot];*(U32*)(f+32)=zm_mask(bits)<<used[slot];*(U32*)(f+16)=census_net[g][slot*2+1];used[slot]+=bits;}
 }
 hash_thread=OSGetCurrentThread();U32 crc=saved_clientfield_hash(&census);hash_thread=0;memcpy(census_before,census_data,sizeof(census_data));return crc;
}
static void census_verify(const ZmProfile*p,int host){
 U32 used[12][8]={{0}};
 for(U32 i=0;i<p->count;++i){const ZmWire*d=p->fields+i;assert(!(used[d->group][d->slot]&d->mask));used[d->group][d->slot]|=d->mask;
  U32 g=d->group==4&&!host?3:d->group;
  U8*f=0;for(U32 j=0;j<census.sets[g].count;++j){U8*x=census.sets[g].fields[j];if(!strcmp(SL_ConvertToString(*(unsigned short*)(x+12)),d->name)){f=x;break;}}
  if(!f){assert(zm_optional(d));continue;}
  assert(word(f,16)==census_net[g][d->slot*2+1]&&word(f,32)==d->mask&&f[44]==d->shift);
  U32 values[]={0,1,zm_mask(d->bits),zm_mask(d->bits)>>1,0x55555555u&zm_mask(d->bits)};
  for(U32 j=0;j<5;++j){U32 wire=values[j]<<d->shift;assert(((wire&word(f,32))>>f[44])==values[j]);}
 }
 for(U32 i=0;i<census_count;++i){U8*a=(U8*)census_data[i],*b=(U8*)census_before[i];for(U32 j=0;j<64;++j)if(!(j>=16&&j<20)&&!(j>=32&&j<36)&&j!=44)assert(a[j]==b[j]);}
 U8*extra=census_find("dive2nuke_visionset");U32 slot=0;while(census_net[5][slot*2+1]!=word(extra,16))++slot;assert(slot<2&&!(used[5][slot]&word(extra,32)));
}
static void test_zm_catalog(void){
 extern int test_host_scope;U32 out=0;
 for(U32 k=0;k<sizeof(zm_profiles)/sizeof(*zm_profiles);++k){const ZmProfile*p=zm_profiles+k;
  U32 groups[12]={0},fits=1;for(U32 i=0;i<p->count;++i)if(++groups[p->fields[i].group]>CF_CAPACITY)fits=0;
  if(!fits){memset(&census,0,sizeof(census));census.finished=1;census.sets[0].count=CF_CAPACITY+1;session_modes=16;assert(!zm_clientfield_layout(&census,0,&out));continue;}
  for(int host=0;host<2;++host)for(int omit=0;omit<2;++omit){
   active=!host;stage=2;session_modes=host?18:16;host_request=host?"1":"0";server=host;test_host_scope=host;clientfield_server_hash=host?0:p->crc;
   U32 raw=census_init(p,host,omit);if(p->crc==0x69791bc3u&&omit)assert(raw==0x7e815a93u);int okay=zm_clientfield_layout(&census,raw,&out);if(!okay)fprintf(stderr,"FAILED %s host=%d omit=%d raw=%08x detail=%s\n",p->label,host,omit,raw,zm_layout_detail);assert(okay&&out==p->crc);census_verify(p,host);
   assert(zm_clientfield_layout(&census,raw,&out)&&out==p->crc);census_verify(p,host);
   /* Capacity failure must leave the entire descriptor array untouched. */
   raw=census_init(p,host,omit);census.sets[0].net_count=0;assert(!zm_clientfield_layout(&census,raw,&out));assert(!memcmp(census_before,census_data,sizeof(census_data)));
  }
 }
 active=1;server=0;test_host_scope=0;host_request="0";session_modes=16;
 const ZmProfile*p=&zm_profiles[0];U32 raw=census_init(p,0,1);clientfield_server_hash=p->crc^1;
 assert(!zm_clientfield_layout(&census,raw,&out));assert(!memcmp(census_before,census_data,sizeof(census_data)));
 /* 32-bit field and first-fit reuse after a large field spills to word 2. */
 ZmWire synthetic[]={{"a_full",0,32,0,0,0,0,0,0xffffffffu},{"b_large",0,30,0,0,0,1,0,0x3fffffffu},{"c_small",0,2,0,0,0,1,30,0xc0000000u}};
 ZmProfile sp={synthetic,3,0,"synthetic"};for(U32 i=0;i<3;++i)sp.crc=zm_wire_crc(sp.crc,synthetic+i);
 raw=census_init(&sp,0,0);clientfield_server_hash=sp.crc;assert(zm_clientfield_layout(&census,raw,&out)&&out==sp.crc);assert(!strcmp(zm_layout_status,"pc_delta"));census_verify(&sp,0);
 session_modes=0;active=0;server=0;clientfield_server_hash=0;
 printf("PASS: %u captured PC schemas, capacity-compatible host/client conversion, Origins converted at the 160-field capacity, callbacks, partial deltas, first-fit word remap, 32-bit fields, idempotence and atomic rejection\n",(U32)(sizeof(zm_profiles)/sizeof(*zm_profiles)));
}
