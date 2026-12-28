#include "host_runtime.h"
#include "schema.h"
#include "event_wire.h"
extern void saved_host_entity(void*,HostMsg*,int,int,const U8*,const U8*,int);
extern void native_entity_delta(void*,HostMsg*,int,const U8*,const U8*,int,int,int,const Field*,const char*,const void*,void*);
extern int host_animation_id(U32,U32*);
extern void saved_host_field_internal(const void*,HostMsg*,int,const U8*,const U8*,const Field*,int,const int*,const int*);
static int nameeq(const char*a,const char*b){while(*a&&*a==*b){++a;++b;}return *a==*b;}
void host_field_internal(const void*si,HostMsg*m,int time,const U8*from,const U8*to,const Field*f,int n,const int*a,const int*b){
 /* Ordinary fields are passed through without the host thread lookup and up to
    eight owner-acquire loads. Check names only after shape and ownership match. */
 int event=f&&f->bits==-94&&(f->size==1||f->size==4);
 int half=f&&f->size==2&&(f->offset==216||f->offset==218);
 if(!(event||half)||!host_scope()){
  saved_host_field_internal(si,m,time,from,to,f,n,a,b);return;
 }
 int etype=half&&f->offset==216&&nameeq(f->name,"eType");
 if(event||etype){
  if(!a||!b){*(U32*)m=1;return;}
  U32 old=0,next=0;
  if(event){if(f->size==1){*(U8*)&old=(U8)event_to_pc(*(const U8*)a);*(U8*)&next=(U8)event_to_pc(*(const U8*)b);}else{old=event_to_pc(*(const U32*)a);next=event_to_pc(*(const U32*)b);}}
  else{*(unsigned short*)&old=(unsigned short)event_type_to_pc(*(const unsigned short*)a);*(unsigned short*)&next=(unsigned short)event_type_to_pc(*(const unsigned short*)b);}
  saved_host_field_internal(si,m,time,from,to,f,n,(const int*)&old,(const int*)&next);return;
 }
 int body=half&&((f->offset==216&&nameeq(f->name,"legsAnim"))||(f->offset==218&&nameeq(f->name,"torsoAnim")));
 if(!body){saved_host_field_internal(si,m,time,from,to,f,n,a,b);return;}
 U32 old=0,next=0,x,y;
 /* The caller supplies selected field-value pointers, including its zero
    baseline when XOR is disabled. Respect those rather than re-reading the
    entity arrays, and replace the values actually consumed by the writer. */
 if(!a||!b||!host_animation_id(*(const unsigned short*)a,&x)||!host_animation_id(*(const unsigned short*)b,&y)){*(U32*)m=1;return;}
 *(unsigned short*)&old=(unsigned short)x;*(unsigned short*)&next=(unsigned short)y;
 saved_host_field_internal(si,m,time,from,to,f,n,(const int*)&old,(const int*)&next);
}
/* Both wire layouts encode un1 at byte 246. Leave it and byte 247 intact. */
static int entity(const U8*s,U8*d){
 if(!s)return 1;
 /* The destination is always an independent 256-byte native-layout scratch record. */
 __builtin_memcpy(d,s,256);
 unsigned short type=*(const unsigned short*)(s+216);
 *(unsigned short*)(d+216)=(unsigned short)event_type_to_pc(type);
 if(type==1||type==2){
  for(int i=144;i<=148;i+=4){U32 value;if(!host_animation_id(*(const U32*)(s+i),&value))return 0;*(U32*)(d+i)=value;}
 }return 1;
}
void host_entity(void*si,HostMsg*m,int time,int type,const U8*from,const U8*to,int flags){
 if(!host_scope()||((const U8*)si)[0x11]){saved_host_entity(si,m,time,type,from,to,flags);return;}
 U32 a[64],b[64];
 if(!entity(from,(U8*)a)||!entity(to,(U8*)b)){*(U32*)m=1;return;}
 if(type<0){*(U32*)m=1;return;}if(type>21)type=21;
 const List*l=&pc_entity_lists[type];
 /* Native ForEType directly indexes its static descriptor array, so merely
    hooking MSG_GetStateFieldListForEntityType cannot fix the host writer. */
 native_entity_delta(si,m,time,from?(U8*)a:0,to?(U8*)b:0,flags,(int)l->count,10,l->fields,0,&l->masks,0);
}
