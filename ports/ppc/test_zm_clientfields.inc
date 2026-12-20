static CafeFieldSystem town;
static U32 town_data[51][16];
static U32 town_net[12][16];
static void town_init(int host){
 memset(&town,0,sizeof(town));memset(town_data,0,sizeof(town_data));town.finished=1;
 for(U32 g=0;g<12;++g){town.sets[g].net_count=g==0?8:g==5?2:1;town.sets[g].net_fields=town_net[g];for(U32 i=0;i<8;++i)town_net[g][2*i+1]=0x100+g*32+i*4;}
 for(U32 i=0;i<50;++i){
  const ZmField*d=&zm_town_fields[i];names[3+i]=d->name;if(d->reserved)continue;
  U8*f=(U8*)town_data[i];*(unsigned short*)(f+12)=(unsigned short)(i+3);
  *(U32*)(f+20)=d->type;*(U32*)(f+24)=d->min;*(U32*)(f+28)=0x3f800000;*(U32*)(f+48)=d->bits;
  U32 g=d->group;if(g==4&&!host)g=3;
  CafeFieldSet*s=&town.sets[g];s->fields[s->count++]=f;
 }
 U8*e=(U8*)town_data[50];names[53]="dive2nuke_visionset";*(unsigned short*)(e+12)=53;*(U32*)(e+48)=1;*(U32*)(e+28)=0x3f800000;
 town.sets[5].fields[town.sets[5].count++]=e;
 for(U32 g=0;g<12;++g){
  CafeFieldSet*s=&town.sets[g];
  for(U32 i=1;i<s->count;++i)for(U32 j=i;j&&strcmp(SL_ConvertToString(*(unsigned short*)(s->fields[j-1]+12)),SL_ConvertToString(*(unsigned short*)(s->fields[j]+12)))>0;--j){U8*t=s->fields[j];s->fields[j]=s->fields[j-1];s->fields[j-1]=t;}
  U32 shift=0;for(U32 i=0;i<s->count;++i){U8*f=s->fields[i];U32 bits=word(f,48);assert(shift+bits<=32);f[44]=(U8)shift;*(U32*)(f+32)=((1u<<bits)-1)<<shift;*(U32*)(f+16)=0x100+g*4;shift+=bits;}
 }
}
static void town_verify(void){
 U32 masks[12]={0};
 for(U32 i=0;i<50;++i){const ZmField*d=&zm_town_fields[i];assert(!(masks[d->group]&d->mask));masks[d->group]|=d->mask;
  if(d->reserved)continue;U8*f=(U8*)town_data[i];assert(f[44]==d->shift&&word(f,32)==d->mask);
  for(U32 value=0;value<(1u<<d->bits);++value){
   U32 wire=value<<d->shift;assert(((wire&word(f,32))>>f[44])==value);
   U32 cafe=value<<f[44];assert(((cafe&d->mask)>>d->shift)==value);
  }
 }
 assert(word(town_data[50],32)==0x80000000u&&((U8*)town_data[50])[44]==31);
 assert(!(masks[5]&word(town_data[50],32)));
}
static void test_zm_layout(void){
 extern int test_host_scope;U32 before[51][16];U32 output;
 active=1;stage=2;session_modes=16;server=0;
 clientfield_server_hash=0;
 town_init(0);U32 raw=saved_clientfield_hash(&town);(void)raw;
 /* Directly hashing with no owner uses native endian, as intended. */
 hash_thread=OSGetCurrentThread();assert(saved_clientfield_hash(&town)==0xd44ddfb5);hash_thread=0;
 assert(pc_clientfield_hash(&town)==0xc00a4ca3);town_verify();
 memcpy(before,town_data,sizeof(before));assert(pc_clientfield_hash(&town)==0xc00a4ca3);assert(!memcmp(before,town_data,sizeof(before)));
 clientfield_server_hash=0xc00a4ca3;pc_clientfield_compare(0xc00a4ca3);assert(last_server==last_local);
 /* Hosting uses its own server group4, client group3 is not copied into it. */
 town_init(1);server=1;active=0;test_host_scope=1;assert(pc_clientfield_hash(&town)==0xc00a4ca3);town_verify();test_host_scope=0;
 /* Host request normalizes server AND local client before host_enabled or
  * first remote packet, keeping initial GSC state and loopback compatible. */
 session_modes=18;host_request="1";town_init(1);assert(pc_clientfield_hash(&town)==0xc00a4ca3);town_verify();
 town_init(0);assert(pc_clientfield_hash(&town)==0xc00a4ca3);town_verify();
 host_request="0";session_modes=16;
 /* Fresh native session and MP retain their native descriptors. */
 town_init(1);memcpy(before,town_data,sizeof(before));pc_clientfield_hash(&town);assert(!memcmp(before,town_data,sizeof(before)));
 session_modes=0;output=0;assert(!zm_clientfield_layout(&town,0xd44ddfb5,&output));assert(!memcmp(before,town_data,sizeof(before)));
 session_modes=16;
 /* Every rejection happens before committing any masks. */
 town_data[0][12]=3;memcpy(before,town_data,sizeof(before));assert(!zm_clientfield_layout(&town,0xd44ddfb5,&output));assert(!memcmp(before,town_data,sizeof(before)));
 town_init(0);town_data[33][6]^=1; /* overlay_lerp float range */
 memcpy(before,town_data,sizeof(before));assert(!zm_clientfield_layout(&town,0xd44ddfb5,&output));assert(!memcmp(before,town_data,sizeof(before)));
 town_init(0);town.sets[0].fields[1]=town.sets[0].fields[0];memcpy(before,town_data,sizeof(before));assert(!zm_clientfield_layout(&town,0xd44ddfb5,&output));assert(!memcmp(before,town_data,sizeof(before)));
 town_init(0);memcpy(before,town_data,sizeof(before));assert(!zm_clientfield_layout(&town,0xd44ddfb4,&output));assert(!memcmp(before,town_data,sizeof(before)));
 session_modes=0;server=0;active=0;
}
