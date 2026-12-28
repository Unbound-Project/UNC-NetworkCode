/* Host mocks retain the PPC layout using indices for 32-bit pointers. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
static const void *ptrs[256];
static unsigned ptr_count;
static unsigned token(const void *p){
 if(!p)return 0;
 for(unsigned i=1;i<=ptr_count;++i)if(ptrs[i]==p)return i;
 assert(ptr_count<255);ptrs[++ptr_count]=p;return ptr_count;
}
static unsigned char *ptr(unsigned i){return i<=ptr_count?(unsigned char*)ptrs[i]:0;}
#define ATLAS_PTR(p) token(p)
#define ATLAS_ADDR(p) ptr(p)
#define ATLAS_VALID(p) ((p)!=0)
#define ATLAS_STRING(p) ATLAS_VALID(p)
#include "atlas.c"
static U8 file[32+BYTES+1],mat[MAT],tex[TEX],tech[32],dummy[16],mat_old[MAT],tex_old[TEX];
static unsigned pos,size,opened,closed,flush,inval,original,submitted,held,pubs;
static int main_thread=1,loaded=1,pool=1,busy,missing,def,available=1,bad_field=-1;
static int fd_ok=1,ready=-1;
static char status[128];
static void *last;
static float got[8];
static const float whole[8]={0,0,1,0,0,1,1,1};
static U8 coords[17*48],tints[17*4];
static float crop[17*8];
static int checked;
void *native_lui_state=dummy;
int Sys_IsMainThread(void){return main_thread;}
int menu_script_ready(void){return loaded;}
int atlas_pool_ready(void){return pool;}
int map_fs_enter(void){assert(!held);if(busy)return 0;held=1;return 1;}
void map_fs_leave(void){assert(held);held=0;}
void *map_fs_client(void){return &pos;}
void *map_fs_command(void){return &size;}
int sdc_open_file(void*c,void*b,const char*p,const char*m,int*fd,int f){
 assert(c==&pos && b==&size && !strcmp(p,"/vol/content/menu_unc_platforms.ub") && !strcmp(m,"r") && f==-1 && held);
 ++opened;pos=0;*fd=14;return missing?-6:0;
}
int FSReadFile(void*c,void*b,void*dst,U32 unit,U32 n,int fd,U32 flags,int all){
 assert(c==&pos && b==&size && unit==1 && fd==14 && !flags && all==-1 && held && !((Addr)dst&63));
 if(n>size-pos)n=size-pos;
 if(!n)return -2;
 memcpy(dst,file+pos,n);pos+=n;return (int)n;
}
int FSCloseFile(void*c,void*b,int fd,int f){assert(c==&pos && b==&size && fd==14 && f==-1 && held);++closed;return fd_ok?0:-1;}
void GX2CalcSurfaceSizeAndAlignment(void *p){
 U32 *s=p;assert(s[0]==1 && s[1]==256 && s[2]==256 && s[3]==1 && s[4]==1 && s[5]==0x32 && !s[6] && s[7]==1 && s[12]==4);
 s[8]=BYTES;s[13]=0xd0000;s[14]=ALIGN;s[15]=64;
 if(bad_field>=0)s[bad_field]^=1;
}
void GX2InitTextureRegs(void *p){U32 *s=p;assert(s[9] && !s[10] && s[30]==1 && s[32]==1 && s[33]==0x10203);}
void DCFlushRange(void *p,U32 n){assert(!((Addr)p&8191) && n==65536 && !memcmp(p,file+32,n));++flush;}
void GX2Invalidate(int mode,void *p,U32 n){assert(mode==2 && p==ptr(WORD(atlas_image,36)) && n==65536 && flush>inval);++inval;}
int native_asset_exists(int t,const char *k){assert(t==6);return available && !strcmp(k,"ui_arrow_right");}
int native_asset_default(int t,const char *k){assert(native_asset_exists(t,k));return def;}
void *native_find_asset(int t,const char *k,int e,int w){assert(native_asset_exists(t,k) && !e && w==-1);return mat;}
void Dvar_SetFromStringByName(const char *k,const char *v){
 assert(main_thread);
 if(!strcmp(k,"ub_unc_local_plat")){assert(!strcmp(v,UNC_PLAYER_ID));return;}
 if(!strcmp(k,"ub_unc_atlas_status")){assert(strlen(v)<sizeof status);strcpy(status,v);}
 else{assert(!strcmp(k,"ub_unc_atlas"));ready=!strcmp(v,"1");}
 ++pubs;
}
int atlas_native_register(const char *k,void **out){assert(!strcmp(k,"white"));*out=mat;++original;return 1;}
void atlas_native_quad(void *m,int n,const void *xyz,const void *uv,const void *color,int layer){
 if(layer==42){
  assert(m==active->material && n==(checked==16?1:8));
  assert(xyz==coords+checked*48 && color==tints+checked*4);
  const float *mapped=uv;
  for(int j=0;j<n*8;j++){
   float base=(j&1?0:0.75f)+0.5f/256;
   assert(mapped[j]==base+crop[8*checked+j]*(63.0f/256));
  }
  checked+=n;return;
 }
 assert(xyz==dummy && color==tex && layer==-7);
 if(m==mat){assert(n==9 && uv==mat);++original;return;}
 assert(n==1 && m==active->material && ptr(WORD(m,0x54))==active->texture);
 assert(ptr(WORD(active->texture,12))==atlas_image && !strcmp((char*)ptr(WORD(m,0)),name));
 memcpy(got,uv,32);++submitted;last=m;
}
static void draw(void *key){atlas_quad(key,1,dummy,whole,tex,-7);}
int main(int argc,char **argv){
 assert(argc==2);FILE *f=fopen(argv[1],"rb");assert(f);size=fread(file,1,sizeof file,f);fclose(f);assert(size==65568);
 WORD(mat,0)=token("ui_arrow_right");mat[0x48]=1;WORD(mat,0x50)=token(tech);
 WORD(mat,0x54)=token(tex);WORD(mat,0x5c)=token(dummy);WORD(tech,0x10)=token(dummy);
 WORD(tex,12)=token(dummy);memcpy(mat_old,mat,MAT);memcpy(tex_old,tex,TEX);
 void *key=0;assert(atlas_register("white",&key) && key==mat);atlas_quad(key,9,dummy,mat,tex,-7);assert(original==2);
 main_thread=0;atlas_enter();atlas_frame();assert(!opened);main_thread=1;
 pool=0;atlas_frame();assert(!opened && !ready);pool=1;
 busy=1;atlas_enter();busy=0;missing=1;
 for(int i=0;i<8;i++)atlas_frame();assert(!opened);atlas_frame();assert(opened==1 && !ready && !held);
 assert(strstr(status,"open F-6 A8192 P64 S13"));
 for(int i=0;i<2000;i++)atlas_frame();assert(opened==3);
 missing=0;
 for(int i=0;i<32;i++){file[i]^=1;atlas_enter();assert(!ready && !active && !flush && !held);file[i]^=1;}
 for(int i=0;i<16;i++)if(i!=9 && i!=11){bad_field=i;atlas_enter();assert(!active && !flush);}
 bad_field=-1;
 size=0;atlas_enter();assert(!ready);size=65567;atlas_enter();assert(!ready);size=65569;atlas_enter();assert(!ready);
 size=65568;fd_ok=0;atlas_enter();assert(!ready && !flush);fd_ok=1;
 def=1;atlas_enter();assert(!ready && flush==1 && inval==1 && !held && closed+3==opened);
 assert(strstr(status,"default F0"));
 U32 s[16];memcpy(s,atlas_image,sizeof s);
 assert(surface_ok(s));s[13]=0;assert(surface_ok(s));s[13]=0x10000;assert(surface_ok(s));
 s[13]=0xd0100;assert(!surface_ok(s));s[13]=0xd0000;s[14]=4096;assert(surface_ok(s));
 s[14]=0;assert(!surface_ok(s));s[14]=16384;assert(!surface_ok(s));
 def=0;mat[0x48]=0;atlas_enter();assert(!ready);mat[0x48]=2;atlas_enter();assert(!ready);mat[0x48]=1;
 WORD(tech,0x10)=0;atlas_enter();assert(!ready);WORD(tech,0x10)=token(dummy);
 atlas_enter();assert(ready && active && flush==1 && inval==1 && !memcmp(mat,mat_old,MAT) && !memcmp(tex,tex_old,TEX));
 assert(!strcmp(status,"ready F0 A8192 P64 S13 M2 R0 D0 K0"));
 assert(!atlas_image[0xab] && !atlas_image[0x13c] && WORD(atlas_image,0xb4)==9 && WORD(atlas_image,0xb0)==WORD(atlas_image,36));
 unsigned before=pubs;
 for(int i=0;i<500;i++)atlas_frame();assert(pubs==before);
 assert(!atlas_register("menu_unc_platforms_11",&key) && !key);
 assert(!atlas_register("menu_unc_platforms_01",&key) && !key);
 assert(!atlas_register("menu_unc_platforms_", &key));
 assert(atlas_register("menu_unc_platforms",&key));draw(key);assert(submitted==1 && !memcmp(got,whole,32));
 void *canonical=last,*handles[11];
 for(unsigned i=0;i<11;i++){
  char k[48];snprintf(k,sizeof k,"menu_unc_platforms_%u",i);assert(atlas_register(k,&handles[i]));draw(handles[i]);
  assert(last==canonical && submitted==i+2);
  for(int j=0;j<4;j++){
   assert(512*got[2*j]==(i%4)*128+(j%2?127:1));
   assert(512*got[2*j+1]==(i/4)*128+(j>=2?127:1));
  }
 }
 unsigned submitted_before=submitted;
 atlas_quad(handles[2],0,dummy,whole,tex,-7);assert(submitted==submitted_before);
 for(int i=0;i<30;i++)atlas_frame();
 assert(!strcmp(status,"ready F0 A8192 P64 S13 M2 R12 D12 K1"));
 for(int i=0;i<17*8;i++)crop[i]=(float)((i+1)%5)/4;
 atlas_quad(handles[3],17,coords,crop,tints,42);assert(checked==17);
 for(int i=0;i<17*8;i++)assert(crop[i]==(float)((i+1)%5)/4);
 atlas_quad(handles[2],32768,dummy,whole,tex,-7);
 atlas_quad((U8*)handles[2]+1,1,dummy,whole,tex,-7);
 assert(submitted==submitted_before);
 Binding *old=active;atlas_detach();assert(!current(old) && !ready && !active);
 draw(handles[5]);assert(submitted==submitted_before && !atlas_register("menu_unc_platforms_5",&key));
 loaded=0;atlas_frame();assert(!active);loaded=1;atlas_frame();assert(active && ready && !current(old));
 assert(atlas_register("menu_unc_platforms_5",&key) && key==handles[5]);draw(key);assert(submitted==submitted_before+1);
 WORD(mat,0x5c)=0;draw(key);assert(!active && submitted==submitted_before+1);atlas_frame();assert(!ready);
 WORD(mat,0x5c)=token(dummy);atlas_enter();assert(ready);
 native_lui_state=tex;draw(key);assert(!active && submitted==submitted_before+1);
 native_lui_state=dummy;atlas_enter();draw(key);assert(submitted==submitted_before+2);
 assert(flush==1 && inval==1 && !held && original==2 && !memcmp(mat,mat_old,MAT) && !memcmp(tex,tex_old,TEX));
 atlas_detach();loaded=0;
 for(int i=0;i<8;i++)atlas_frame();assert(!active);
 atlas_frame();assert(active && ready);
 puts("PASS UI3 17-quad batches, invalid handles, cropped UVs, atlas loader, UBI1, surface errors, native D0000 GX2, diagnostics, retry bounds, 11 cells, stale handles, VM retry + reload");
 return 0;
}
