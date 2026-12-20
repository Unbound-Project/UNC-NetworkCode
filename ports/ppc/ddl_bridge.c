#include "ddl_bridge.h"
extern const DdlDef*gametype_settings_ddl;
extern int pc_settings_in_progress(void);
extern const U8*pc_settings_prior(void);
extern const DdlDef*saved_ddl_load(const char*,int);
extern int saved_ddl_convert(const DdlDef*,const DdlDef*,U8*,U8*,int);
extern void Dvar_SetFromStringByName(const char*,const char*),OSReport(const char*,...);
typedef struct {const DdlDef*s,*d;const U8*before,*prior;U8*after;U32 mapped,source_only,target_only;const char*error,*field;} Audit;
static U32 numeric_conversions;
static int equal(const char*a,const char*b){if(!a||!b)return 0;while(*a&&*b){char x=*a++,y=*b++;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return 0;}return *a==*b;}
static U32 be32(const U8*p){return ((U32)p[0]<<24)|((U32)p[1]<<16)|((U32)p[2]<<8)|p[3];}
static void number(const char*k,U32 v){char b[16],t[12];int i=0,j=0;do{t[i++]=(char)('0'+v%10);v/=10;}while(v);while(i)b[j++]=t[--i];b[j]=0;Dvar_SetFromStringByName(k,b);}
static int fail(Audit*a,const char*why,const char*field){a->error=why;a->field=field?field:"";return 0;}
static int hash_name(const char*n){U32 h=5381;while(*n){U8 c=(U8)*n++;if(c>='A'&&c<='Z')c+=32;h=h*33+c;}return (int)h;}
static const DdlMember*find(const DdlStruct*s,const char*n){int h=hash_name(n);if(s->hashes){for(int i=0;i<s->count;++i)if(s->hashes[i].hash==h){int j=s->hashes[i].index;if(j>=0&&j<s->count&&equal(s->members[j].name,n))return s->members+j;}return 0;}for(int i=0;i<s->count;++i)if(equal(s->members[i].name,n))return s->members+i;return 0;}
static int valid(const DdlDef*d){
 if(!d||d->size<=0||d->size>24192||d->count<1||d->count>64||!d->structs)return 0;
 for(int i=0;i<d->count;++i){const DdlStruct*s=d->structs+i;if(s->size<0||s->size>d->size||s->count<0||s->count>512||!s->members)return 0;
  for(int j=0;j<s->count;++j){const DdlMember*m=s->members+j;
   if(!m->name||m->offset<0||m->size<=0||m->size>s->size||m->offset>s->size-m->size||m->arraySize<1||m->arraySize>1024||m->size%m->arraySize||m->type<0||m->type>8)return 0;
   if(m->type==8&&(m->externalIndex<0||m->externalIndex>=d->count||m->size/m->arraySize!=d->structs[m->externalIndex].size))return 0;
  }
 }return 1;
}
/* DDL_Buffer_ReadBits on PC and Cafe uses the same LSB-first payload bits,
   starting after the 48-byte header. Offsets were audited in both builds. */
static U32 bits(const U8*p,U32 off,U32 n){U32 v=0;off+=384;for(U32 i=0;i<n;++i)v|=(U32)((p[(off+i)>>3]>>((off+i)&7))&1)<<i;return v;}
static void copy_bits(U8*d,const U8*s,U32 off,U32 n){off+=384;for(U32 i=0;i<n;++i){U32 k=off+i;U8 mask=(U8)(1u<<(k&7));d[k>>3]=(U8)((d[k>>3]&~mask)|(s[k>>3]&mask));}}
#include "typed_numeric.inc"
static int same_value(Audit*a,const DdlMember*s,const DdlMember*d,U32 so,U32 to){
 U32 sn=(U32)(s->size/s->arraySize),dn=(U32)(d->size/d->arraySize);
 if(s->type==7){
  if(sn%8||dn%8)return fail(a,"string_alignment",s->name);
  for(U32 i=0;i<sn/8;++i){U32 x=bits(a->before,so+i*8,8);if(i>=dn/8||bits(a->after,to+i*8,8)!=x)return fail(a,"string_value_changed",s->name);if(!x)return 1;}
  return sn==dn?1:fail(a,"string_width_changed",s->name);
 }
 if(sn>32||dn>32){if(sn!=dn)return fail(a,"wide_width_changed",s->name);for(U32 i=0;i<sn;){U32 n=sn-i>32?32:sn-i;if(bits(a->before,so+i,n)!=bits(a->after,to+i,n))return fail(a,"wide_value_changed",s->name);i+=n;}return 1;}
 U32 x=bits(a->before,so,sn),y=bits(a->after,to,dn);
 if(s->type==3){int sx=sn==32?(int)x:(int)(x<<(32-sn))>>(32-sn);int dy=dn==32?(int)y:(int)(y<<(32-dn))>>(32-dn);return sx==dy?1:fail(a,"signed_value_changed",s->name);}
 if(s->type==6&&s->rangeLimit!=d->rangeLimit){
  int delta=d->rangeLimit-s->rangeLimit;
  if(s->rangeLimit<0||s->rangeLimit>30||d->rangeLimit<0||d->rangeLimit>30)return fail(a,"fixedpoint_scale",s->name);
  if(delta>0){if(x>(0xffffffffu>>delta))return fail(a,"fixedpoint_overflow",s->name);x<<=delta;}
  else{U32 shift=(U32)-delta;if(x&((1u<<shift)-1))return fail(a,"fixedpoint_precision_loss",s->name);x>>=shift;}
 }
 return x==y?1:fail(a,"numeric_value_changed",s->name);
}
static int walk(Audit*a,int si,int di,U32 sb,U32 db,int depth,int phase){
 if(depth>8)return fail(a,"struct_depth","");const DdlStruct*s=a->s->structs+si,*d=a->d->structs+di;
 for(int i=0;i<s->count;++i){const DdlMember*m=s->members+i,*n=find(d,m->name);
  if(find(s,m->name)!=m){if(!phase)++a->source_only;continue;}
  if(!n){if(!phase)++a->source_only;continue;}
  if(m->type!=n->type&&!(numeric(m->type)&&numeric(n->type)))return fail(a,"unsupported_type_change",m->name);
  if((m->arraySize>1)!=(n->arraySize>1))return fail(a,"array_shape_changed",m->name);
  U32 ms=(U32)(m->size/m->arraySize),ns=(U32)(n->size/n->arraySize);int count=m->arraySize<n->arraySize?m->arraySize:n->arraySize;
  if(!phase&&m->arraySize>count)a->source_only+=(U32)(m->arraySize-count);
  for(int j=0;j<count;++j){U32 so=sb+(U32)m->offset+ms*(U32)j,to=db+(U32)n->offset+ns*(U32)j;
   if(so>(U32)a->s->size||ms>(U32)a->s->size-so||to>(U32)a->d->size||ns>(U32)a->d->size-to)return fail(a,"member_bounds",m->name);
   if(m->type==8){if(!walk(a,m->externalIndex,n->externalIndex,so,to,depth+1,phase))return 0;}
   else if(m->type!=n->type){
    if(ms>32||ns>32)return fail(a,"numeric_width",m->name);
    U32 expected;if(!numeric_value(a,m,n,bits(a->before,so,ms),&expected))return 0;
    if(!phase){++a->mapped;++numeric_conversions;}
    else if(phase==1)write_bits(a->after,to,ns,expected);
    else if(bits(a->after,to,ns)!=expected)return fail(a,"converted_value_changed",m->name);
   }else if(!phase)++a->mapped;
   else if(!same_value(a,m,n,so,to))return 0;
  }
 }
 if(phase==2)return 1;
 /* Preserve the prior native values for fields/elements absent from PC. */
 for(int i=0;i<d->count;++i){const DdlMember*n=d->members+i,*m=find(s,n->name);U32 off=db+(U32)n->offset;
  if(!m||find(d,n->name)!=n){if(!phase)++a->target_only;else if(a->prior)copy_bits(a->after,a->prior,off,(U32)n->size);}
  else if(n->arraySize>m->arraySize){U32 unit=(U32)(n->size/n->arraySize),skip=unit*(U32)m->arraySize;if(!phase)a->target_only+=(U32)(n->arraySize-m->arraySize);else if(a->prior)copy_bits(a->after,a->prior,off+skip,(U32)n->size-skip);}
 }return 1;
}
static void publish(const Audit*a,const char*status){
 Dvar_SetFromStringByName("ub_gts_convert_status",status);Dvar_SetFromStringByName("ub_gts_convert_field",a->field?a->field:"");
 number("ub_gts_convert_mapped",a->mapped);number("ub_gts_convert_source_only",a->source_only);number("ub_gts_convert_native_only",a->target_only);
 number("ub_gts_numeric_conversions",numeric_conversions);
 {static const char*shown_status,*shown_field;static U32 shown[3];                           /* F110: on a change only (settings.c) */
  if(status!=shown_status||a->field!=shown_field||a->mapped!=shown[0]||a->source_only!=shown[1]||a->target_only!=shown[2]){
   shown_status=status;shown_field=a->field;shown[0]=a->mapped;shown[1]=a->source_only;shown[2]=a->target_only;
   OSReport("[PC10 DDL] %s mapped=%u source_only=%u native_only=%u field=%s\n",status,a->mapped,a->source_only,a->target_only,a->field?a->field:"");}}
}
static char differences[4096];static U32 diff_used,diff_count,diff_truncated;
const char*pc_ddl_differences(void){return differences;}
static void diff_text(const char*s){while(*s){if(diff_used+1>=sizeof(differences)){diff_truncated=1;return;}differences[diff_used++]=*s++;}differences[diff_used]=0;}
static void diff_num(int v){char b[16],t[12];U32 n=v<0?0u-(U32)v:(U32)v;int i=0,j=0;if(v<0)b[j++]='-';do{t[i++]=(char)('0'+n%10);n/=10;}while(n);while(i)b[j++]=t[--i];b[j]=0;diff_text(b);}
static void schema_differences(const DdlDef*s,const DdlDef*d,int si,int di,int depth){
 if(depth>8)return;const DdlStruct*ss=s->structs+si,*ds=d->structs+di;
 for(int i=0;i<ss->count;++i){const DdlMember*m=ss->members+i,*n=find(ds,m->name);if(find(ss,m->name)!=m||!n)continue;
  if(m->type!=n->type||m->size/m->arraySize!=n->size/n->arraySize||m->rangeLimit!=n->rangeLimit||m->arraySize!=n->arraySize){
   ++diff_count;diff_text(ss->name);diff_text(".");diff_text(m->name);diff_text(" pc(type,bits,range,array)=");diff_num(m->type);diff_text(",");diff_num(m->size/m->arraySize);diff_text(",");diff_num(m->rangeLimit);diff_text(",");diff_num(m->arraySize);
   diff_text(" wiiu=");diff_num(n->type);diff_text(",");diff_num(n->size/n->arraySize);diff_text(",");diff_num(n->rangeLimit);diff_text(",");diff_num(n->arraySize);diff_text("\n");
  }
  if(m->type==8&&n->type==8)schema_differences(s,d,m->externalIndex,n->externalIndex,depth+1);
 }
}
const DdlDef*pc_ddl_load(const char*name,int version){
 if(pc_settings_in_progress()&&version==30&&equal(name,"ddl_mp/gametype_settings.ddl")&&gametype_settings_ddl&&gametype_settings_ddl->version==27){Dvar_SetFromStringByName("ub_gts_convert_status","source_v30_supplied");return &pc_ddl_v30;}
 return saved_ddl_load(name,version);
}
int pc_ddl_convert(const DdlDef*s,const DdlDef*d,U8*buffer,U8*scratch,int size){
 if(s!=&pc_ddl_v30||!pc_settings_in_progress()||d!=gametype_settings_ddl||d->version!=27)return saved_ddl_convert(s,d,buffer,scratch,size);
 Audit a={s,d,0,pc_settings_prior(),buffer,0,0,0,0,0};
 differences[0]=0;numeric_conversions=diff_used=diff_count=diff_truncated=0;number("ub_gts_converted_ddl",0);
 if(size!=3072||!buffer||!scratch||!valid(s)||!valid(d)||be32(buffer+4)!=30||buffer[10]!=0||buffer[11]!=2||buffer[12]!=0xbe||buffer[13]!=0xef){publish(&a,"invalid_schema_or_buffer");return 0;}
 schema_differences(s,d,0,0,0);number("ub_gts_schema_differences",diff_count);number("ub_gts_schema_report_truncated",diff_truncated);
 if(!a.prior||be32(a.prior+4)!=27)a.prior=0;
 U8 before[3072];for(int i=0;i<3072;++i)before[i]=buffer[i];a.before=before;
 if(!find(d->structs,"timelimit")||!find(d->structs,"scorelimit")||!walk(&a,0,0,0,0,0,0)||!a.mapped){publish(&a,a.error?a.error:"missing_core_settings");return 0;}
 if(a.target_only&&!a.prior){publish(&a,"native_defaults_unavailable");return 0;}
 int rc=saved_ddl_convert(s,d,buffer,scratch,size);
 if(!rc||be32(buffer+4)!=27||!walk(&a,0,0,0,0,0,1)||!walk(&a,0,0,0,0,0,2)){
  for(int i=0;i<3072;++i)buffer[i]=before[i];publish(&a,a.error?a.error:"native_converter_failed");return 0;
 }
 number("ub_gts_converted_ddl",be32(buffer+4));publish(&a,a.source_only?"ok_shared_fields_source_only_logged":"ok_all_fields");return rc;
}

/* Reverse host conversion: source values remain immutable; destination-only
   fields start from the captured compatible PC settings template. */
extern const U8 host_pc_settings_template[3072];
int host_settings_convert(const U8*source,U8*out,U8*scratch){
 const DdlDef*s=gametype_settings_ddl,*d=&pc_ddl_v30;
 if(!source||!out||!scratch||!valid(s)||!valid(d)||s->version!=27||be32(source+4)!=27||source[10]||source[11]!=2||source[12]!=0xbe||source[13]!=0xef)return 0;
 /* The active host settings and caller's output remain unchanged on failure. */
 __UINTPTR_TYPE__ x=(__UINTPTR_TYPE__)source,y=(__UINTPTR_TYPE__)out,z=(__UINTPTR_TYPE__)scratch;
 if((x>y?x-y:y-x)<3072||(x>z?x-z:z-x)<3072||(y>z?y-z:z-y)<3072)return 0;
 U8 converted[3072];
 Audit a={s,d,source,host_pc_settings_template,converted,0,0,0,0,0};
 if(!walk(&a,0,0,0,0,0,0)||!a.mapped)return 0;
 for(int i=0;i<3072;++i)converted[i]=source[i];
 if(!saved_ddl_convert(s,d,converted,scratch,3072)||be32(converted+4)!=30||!walk(&a,0,0,0,0,0,1)||!walk(&a,0,0,0,0,0,2))return 0;
 for(int i=0;i<3072;++i)out[i]=converted[i];
 return (d->size+384+7)/8;
}
