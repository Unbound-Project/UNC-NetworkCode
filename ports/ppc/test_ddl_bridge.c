#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "ddl_bridge.c"
static DdlDef native_def;const DdlDef*gametype_settings_ddl=&native_def;
static DdlStruct structures[4];static DdlMember members[4][512];
static U8 prior[3072],wire[3072],scratch[3072],saved[3072];
static int in_progress=1,converter_calls,corrupt,reverse;
static char status[96],field[96];
int pc_settings_in_progress(void){return in_progress;}
const U8*pc_settings_prior(void){return prior;}
void OSReport(const char*f,...){(void)f;}
void Dvar_SetFromStringByName(const char*k,const char*v){if(!strcmp(k,"ub_gts_convert_status"))snprintf(status,sizeof(status),"%s",v);if(!strcmp(k,"ub_gts_convert_field"))snprintf(field,sizeof(field),"%s",v);}
const DdlDef*saved_ddl_load(const char*n,int v){(void)n;(void)v;return (const DdlDef*)1;}
static void put(U8*p,U32 off,U32 count,U32 value){for(U32 k=0;k<count;++k){U32 b=off+k+384;U8 mask=(U8)(1u<<(b&7));p[b>>3]=(U8)((p[b>>3]&~mask)|(((value>>k)&1)?mask:0));}}
static U32 get(const U8*p,U32 off,U32 count){U32 value=0;for(U32 k=0;k<count;++k){U32 b=off+k+384;if(p[b>>3]&(1u<<(b&7)))value|=1u<<k;}return value;}
static void model(const DdlDef*s,const DdlDef*d,int si,int di,U32 so,U32 to,const U8*old,U8*newbuf){
 const DdlStruct*ss=s->structs+si,*ds=d->structs+di;
 for(int i=0;i<ss->count;++i){const DdlMember*sm=find(ss,ss->members[i].name),*dm=find(ds,sm->name);if(!dm||sm->type!=dm->type)continue;
  int n=sm->arraySize<dm->arraySize?sm->arraySize:dm->arraySize;U32 sb=(U32)(sm->size/sm->arraySize),db=(U32)(dm->size/dm->arraySize);
  for(int j=0;j<n;++j){U32 x=so+(U32)sm->offset+(U32)j*sb,y=to+(U32)dm->offset+(U32)j*db;
   if(sm->type==8)model(s,d,sm->externalIndex,dm->externalIndex,x,y,old,newbuf);
   else if(sm->type==7){U32 bytes=sb/8<db/8?sb/8:db/8;for(U32 k=0;k<bytes;++k){U32 ch=get(old,x+k*8,8);put(newbuf,y+k*8,8,ch);if(!ch)break;}}
   else{U32 v=get(old,x,sb);if(sm->type==3&&sb<32)v=(U32)((int)(v<<(32-sb))>>(32-sb));
    if(sm->type==6){int delta=dm->rangeLimit-sm->rangeLimit;if(delta>0)v<<=delta;else v>>=-delta;}
    put(newbuf,y,db,v);
   }
  }
 }
}
int saved_ddl_convert(const DdlDef*s,const DdlDef*d,U8*b,U8*t,int n){
 ++converter_calls;if(!reverse&&(!in_progress||s!=&pc_ddl_v30))return 91;
 assert(n==3072);memset(t,0,(size_t)n);t[7]=(U8)d->version;t[11]=2;t[12]=0xbe;t[13]=0xef;
 model(s,d,0,0,0,0,b,t);memcpy(b,t,(size_t)n);
 if(corrupt){const DdlMember*m=find(d->structs,"scorelimit");put(b,(U32)m->offset,(U32)m->size,1);}
 return 1;
}
static void prepare(void){
 native_def=pc_ddl_v30;native_def.version=27;native_def.size+=16;native_def.structs=structures;
 for(int i=0;i<4;++i){structures[i]=pc_ddl_v30.structs[i];structures[i].members=members[i];structures[i].hashes=0;memcpy(members[i],pc_ddl_v30.structs[i].members,(size_t)structures[i].count*sizeof(DdlMember));}
 structures[0].size+=16;for(int j=0;j<structures[0].count;++j)members[0][j].offset+=8;
 for(int j=0;j<structures[1].count;++j)if(members[1][j].type==2){members[1][j].type=0;break;} /* Nested cross-type leaves in arrays. */
 for(int j=0;j<structures[0].count;++j)if(equal(members[0][j].name,"timelimit"))members[0][j].rangeLimit=3;
 members[0][structures[0].count++]=(DdlMember){"cafe_only",8,pc_ddl_v30.size+8,2,0,255,255,255,1,-1,3};
 memset(prior,0,sizeof(prior));prior[7]=27;put(prior,(U32)pc_ddl_v30.size+8,8,0x6a);
 memset(wire,0,sizeof(wire));wire[7]=30;wire[11]=2;wire[12]=0xbe;wire[13]=0xef;
 const DdlMember*t=find(pc_ddl_v30.structs,"timelimit"),*score=find(pc_ddl_v30.structs,"scorelimit"),*signed_field=find(pc_ddl_v30.structs,"disableweapondrop");
 put(wire,(U32)t->offset,(U32)t->size,12);put(wire,(U32)score->offset,(U32)score->size,100);put(wire,(U32)signed_field->offset,1,1);
 const DdlMember*load=find(pc_ddl_v30.structs,"cacloadouts"),*str=find(pc_ddl_v30.structs+load->externalIndex,"customclassname");
 for(U32 j=0;j<6;++j)put(wire,(U32)(load->offset+str->offset)+8*j,8,(U8)"Alpha"[j]);
 memcpy(saved,wire,sizeof(wire));
}
int main(void){
 prepare();assert(valid(&pc_ddl_v30)&&valid(&native_def));
 assert(find(pc_ddl_v30.structs,"idleflagdecay")->offset==371); /* Captured live lookup order, not first array entry. */
 assert(pc_ddl_load("ddl_mp/gametype_settings.ddl",30)==&pc_ddl_v30);
 assert(pc_ddl_load("stats.ddl",30)==(const DdlDef*)1);assert(pc_ddl_load("ddl_mp/gametype_settings.ddl",29)==(const DdlDef*)1);
 assert(pc_ddl_convert(&pc_ddl_v30,&native_def,wire,scratch,3072)==1&&be32(wire+4)==27);
 const DdlMember*t=find(native_def.structs,"timelimit"),*score=find(native_def.structs,"scorelimit");
 assert(get(wire,(U32)t->offset,(U32)t->size)==24&&get(wire,(U32)score->offset,(U32)score->size)==100);
 assert(get(wire,(U32)pc_ddl_v30.size+8,8)==0x6a&&strstr(status,"ok_"));
 FILE*fixture=fopen("pc_settings_fixture.bin","rb");assert(fixture&&fread(wire,1,sizeof(wire),fixture)==sizeof(wire));fclose(fixture);assert(pc_ddl_convert(&pc_ddl_v30,&native_def,wire,scratch,3072)==1&&be32(wire+4)==27);
 memcpy(wire,saved,sizeof(wire));corrupt=1;assert(!pc_ddl_convert(&pc_ddl_v30,&native_def,wire,scratch,3072)&&!memcmp(wire,saved,sizeof(wire))&&strstr(status,"value_changed"));corrupt=0;
 memcpy(wire,saved,sizeof(wire));int before=converter_calls;
 ((DdlMember*)t)->type=2;assert(pc_ddl_convert(&pc_ddl_v30,&native_def,wire,scratch,3072)&&converter_calls==before+1);assert(get(wire,(U32)t->offset,(U32)t->size)==3);((DdlMember*)t)->type=6;
 memcpy(wire,saved,sizeof(wire));
 const DdlMember*destroy=find(pc_ddl_v30.structs,"destroytime");DdlMember*dest=(DdlMember*)find(native_def.structs,"destroytime");int oldtype=dest->type;dest->type=2;
 put(wire,(U32)destroy->offset,(U32)destroy->size,120);assert(pc_ddl_convert(&pc_ddl_v30,&native_def,wire,scratch,3072));assert(get(wire,(U32)dest->offset,(U32)dest->size)==30);assert(strstr(pc_ddl_differences(),"destroytime"));
 memcpy(wire,saved,sizeof(wire));put(wire,(U32)destroy->offset,(U32)destroy->size,121);U8 rejected[3072];memcpy(rejected,wire,sizeof(wire));assert(!pc_ddl_convert(&pc_ddl_v30,&native_def,wire,scratch,3072)&&!memcmp(wire,rejected,sizeof(wire))&&strstr(status,"precision_loss"));dest->type=oldtype;
 memcpy(wire,saved,sizeof(wire));
 /* Exercise each supported numeric pair independently, exact and rejection edges. */
 Audit a={0};DdlMember ns={"n",32,0,2,0,0,0,0,1,0,0},nd=ns;U32 result;
 ns.type=6;ns.rangeLimit=2;nd.type=5;assert(numeric_value(&a,&ns,&nd,121,&result)&&result==0x41f20000); /* 30.25 */
 ns.type=5;nd.type=6;nd.rangeLimit=2;assert(numeric_value(&a,&ns,&nd,0x41f20000,&result)&&result==121);
 nd.type=2;assert(!numeric_value(&a,&ns,&nd,0x41f20000,&result));assert(numeric_value(&a,&ns,&nd,0x41f00000,&result)&&result==30);
 ns.type=3;ns.size=8;nd.type=5;assert(numeric_value(&a,&ns,&nd,0xff,&result)&&result==0xbf800000);
 ns.type=5;ns.size=32;nd.type=3;nd.size=8;assert(numeric_value(&a,&ns,&nd,0xbf800000,&result)&&result==255);
 nd.type=2;assert(!numeric_value(&a,&ns,&nd,0xbf800000,&result));assert(!numeric_value(&a,&ns,&nd,0x7f800000,&result));assert(!numeric_value(&a,&ns,&nd,0x7fc00000,&result));
 assert(!numeric_value(&a,&ns,&nd,1,&result));assert(numeric_value(&a,&ns,&nd,0x80000000,&result)&&result==0);
 ns.type=2;ns.size=32;nd.type=5;nd.size=32;assert(!numeric_value(&a,&ns,&nd,0x1000001,&result));assert(numeric_value(&a,&ns,&nd,0x1000000,&result)&&result==0x4b800000);
 nd.type=3;assert(!numeric_value(&a,&ns,&nd,0x80000000,&result));nd.type=2;nd.size=8;assert(!numeric_value(&a,&ns,&nd,256,&result));
 for(int st=0;st<=6;++st)for(int dt=0;dt<=6;++dt)if(numeric(st)&&numeric(dt)){ns.type=st;ns.size=32;ns.rangeLimit=2;nd.type=dt;nd.size=32;nd.rangeLimit=3;U32 in=st==5?0x41f00000:st==6?120:30;assert(numeric_value(&a,&ns,&nd,in,&result));assert(result==(dt==5?0x41f00000:dt==6?240:30));}

 /* Reverse conversion must preserve semantics and both caller buffers on failure. */
 prepare();prior[11]=2;prior[12]=0xbe;prior[13]=0xef;reverse=1;
 const DdlMember*nt=find(native_def.structs,"timelimit"),*pt=find(pc_ddl_v30.structs,"timelimit");
 put(prior,(U32)nt->offset,(U32)nt->size,240); /* native fixed point /8 -> PC /4 */
 U8 immutable[3072],destination[3072];memcpy(immutable,prior,3072);memset(destination,0xa5,3072);
 assert(host_settings_convert(prior,destination,scratch)>0);
 assert(be32(destination+4)==30&&get(destination,(U32)pt->offset,(U32)pt->size)==120&&!memcmp(prior,immutable,3072));
 memcpy(saved,destination,3072);corrupt=1;
 assert(!host_settings_convert(prior,destination,scratch)&&!memcmp(saved,destination,3072)&&!memcmp(prior,immutable,3072));corrupt=0;
 assert(!host_settings_convert(prior,prior,scratch)&&!memcmp(prior,immutable,3072));
 put(prior,(U32)nt->offset,(U32)nt->size,241); /* half-PC-unit cannot round silently */
 assert(!host_settings_convert(prior,destination,scratch)&&!memcmp(saved,destination,3072));
 reverse=0;
 prior[7]=0;assert(!pc_ddl_convert(&pc_ddl_v30,&native_def,wire,scratch,3072)&&!strcmp(status,"native_defaults_unavailable"));prior[7]=27;
 in_progress=0;assert(pc_ddl_load("ddl_mp/gametype_settings.ddl",30)==(const DdlDef*)1);assert(pc_ddl_convert(&pc_ddl_v30,&native_def,wire,scratch,3072)==91);
 puts("PASS: all 36 numeric type pairs, destroytime fixed-point to integer, float/sign/range/precision rejection, schema difference report, nested arrays, native-only preservation, captured fixture, rollback and stock fallback");return 0;
}
