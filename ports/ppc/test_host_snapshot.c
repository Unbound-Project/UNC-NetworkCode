#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "host_snapshot.c"
static int scoped,original,encoded,allow_animation=1,event_test,expected_table=1;static U32 expected_old,expected_next;
static int scope_calls;int host_scope(void){++scope_calls;return scoped;}
int host_animation_id(U32 v,U32*out){if(!allow_animation)return 0;*out=v==582?583:v;return 1;}
void saved_host_entity(void*a,HostMsg*b,int c,int d,const U8*e,const U8*f,int g){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;++original;}
void native_entity_delta(void*si,HostMsg*m,int t,const U8*a,const U8*b,int flags,int count,int bits,const Field*fields,const char*name,const void*masks,void*gen){
 (void)si;(void)m;(void)t;(void)flags;assert(a&&b&&count==(int)pc_entity_lists[expected_table].count&&bits==10&&fields==pc_entity_lists[expected_table].fields&&!name&&masks==&pc_entity_lists[expected_table].masks&&!gen);
 const Field*f=fields;while(f<fields+count&&strcmp(f->name,"un1"))++f;
 assert(f<fields+count&&f->offset==246&&f->size==1&&f->bits==8);
 assert(a[f->offset]==0&&b[f->offset]==0x7a&&b[247]==0x55);
 if(expected_table==1)assert(*(const U32*)(b+144)==583);else assert(*(const unsigned short*)(b+216)==107);++encoded;
}
void saved_host_field_internal(const void*a,HostMsg*b,int c,const U8*d,const U8*e,const Field*f,int g,const int*h,const int*i){(void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g;if(event_test){U32 x=f->size==1?*(const U8*)h:f->size==2?*(const unsigned short*)h:*(const U32*)h,y=f->size==1?*(const U8*)i:f->size==2?*(const unsigned short*)i:*(const U32*)i;assert(x==expected_old&&y==expected_next);}else assert(*(const unsigned short*)h==0&&*(const unsigned short*)i==583);}
int main(void){
 U32 old[64]={0},now[64]={0},saved[64];U8*o=(U8*)old,*n=(U8*)now;*(unsigned short*)(n+216)=1;n[246]=0x7a;n[247]=0x55;now[36]=582;memcpy(saved,now,256);
 U8 si[32]={0};HostMsg m={0};host_entity(si,&m,1,1,o,n,0);assert(original==1&&!encoded);
 scoped=1;host_entity(si,&m,1,1,o,n,0);assert(encoded==1&&!memcmp(saved,now,256));
 si[17]=1;host_entity(si,&m,1,1,o,n,0);assert(original==2&&encoded==1);si[17]=0;
 U32 av=0,bv=0;*(unsigned short*)&bv=582;Field f={"legsAnim",216,2,11,0};host_field_internal(si,&m,0,o,n,&f,0,(int*)&av,(int*)&bv);
 event_test=1;
 {
  int before_scope=scope_calls;
  Field ordinary={"solid",136,4,24,0},wrong_width={"other",192,2,-94,0};
  U32 oa=0x1234,ob=0xabcde;
  expected_old=oa;expected_next=ob;
  host_field_internal(si,&m,0,o,n,&ordinary,0,(int*)&oa,(int*)&ob);
  expected_old=*(const unsigned short*)&oa;expected_next=*(const unsigned short*)&ob;
  host_field_internal(si,&m,0,o,n,&wrong_width,0,(int*)&oa,(int*)&ob);
  assert(scope_calls==before_scope);
  Field candidate={"groundEntityNum",218,2,-96,0};
  host_field_internal(si,&m,0,o,n,&candidate,0,(int*)&oa,(int*)&ob);
  assert(scope_calls==before_scope+1);
  U8 copy_check[256];assert(entity(n,copy_check));assert(!memcmp(copy_check,n,144));
  assert(!memcmp(copy_check+152,n+152,104));
  puts("PASS: ordinary field bypass, near-miss name, scratch layout");
 }

 Field ev={"events[0]",192,1,-94,0},ps={"unpredictableEvents[0]",384,4,-94,0},et={"eType",216,2,-58,0};
 for(U32 v=0;v<239;++v){U32 a=0,b=0;expected_old=0;expected_next=v;*(U8*)&b=(U8)event_from_pc(v);host_field_internal(si,&m,0,o,n,&ev,0,(int*)&a,(int*)&b);b=event_from_pc(v);host_field_internal(si,&m,0,o,n,&ps,0,(int*)&a,(int*)&b);}
 U32 ea=0,eb=0;*(unsigned short*)&ea=108;*(unsigned short*)&eb=107;expected_old=107;expected_next=106;host_field_internal(si,&m,0,o,n,&et,0,(int*)&ea,(int*)&eb);
 scoped=0;expected_old=108;expected_next=107;host_field_internal(si,&m,0,o,n,&et,0,(int*)&ea,(int*)&eb);scoped=1;event_test=0;
 allow_animation=0;host_entity(si,&m,1,1,o,n,0);assert(*(U32*)&m==1&&encoded==1&&!memcmp(saved,now,256));
 U8 scratch[256];allow_animation=1;
 for(U32 v=0;v<239;++v){*(unsigned short*)(n+216)=(unsigned short)event_type_from_pc(21+v);assert(entity(n,scratch));assert(*(unsigned short*)(scratch+216)==21+v);assert(*(unsigned short*)(n+216)==event_type_from_pc(21+v));}
 *(unsigned short*)(n+216)=108;expected_table=21;*(U32*)&m=0;int before=encoded;host_entity(si,&m,1,108,o,n,0);assert(encoded==before+1&&!*(U32*)&m&&*(unsigned short*)(n+216)==108);
 puts("PASS: explicit PC writer descriptor, scratch-only animation/ushort conversion, demo/native fallback and unknown animation rejection");
}
