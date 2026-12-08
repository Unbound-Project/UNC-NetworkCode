/* Reuse retail ui_globe and its native population dot generator. MP UNC menu
 * only; own CPU/GPU backing avoids overwriting the stock playlistpop texture. */
#include "globe_points.h"
#include "globe_soften.h"
extern int native_population_complete(void),native_population_ready(void),Sys_IsMainThread(void);
extern int native_bandwidth_test(void);
extern void native_population_generate(void),native_population_internal(void*,const U8*);
extern U8*native_image_register(const char*,unsigned char,int);
extern void GX2CalcSurfaceSizeAndAlignment(void*),DCFlushRange(void*,U32);
extern void GX2InitTextureRegs(void*),GX2Invalidate(U32,void*,U32);
extern U8*native_heat_image;
static U8 globe_image[328] __attribute__((aligned(256)));
static U8 globe_storage[4194304+8191];
static U8*globe_pixels;
#define GLOBE_BYTES 4194304u
extern U8 native_population_generated;
static U8 globe_zip[65536],globe_last[648];
static U8*globe_previous,*globe_source;
static U32 globe_source_pixels;static int globe_owned,globe_ready;
static int globe_on(void){return !active&&!(session_modes&16)&&value("ub_unc_globe");}
static U32 globe_word(const U8*p,unsigned o){return *(const U32*)(p+o);}
static void globe_set(U8*p,unsigned o,U32 v){*(U32*)(p+o)=v;}
static void globe_release(void){
 if(globe_owned&&native_heat_image==globe_image){native_heat_image=0;native_population_generated=0;}
 globe_owned=globe_ready=0;globe_source=0;globe_previous=0;
}
static void globe_frame(void){
 /* Zombies' native material has no population sampler. Publish the same
    validated UNC grid for its Lua sprite overlay, never stock map markers. */
 static U32 published;static int visible;
 int show=(session_modes&16)&&value("ub_unc_globe");
 if(show){U8 cells[648];U32 generation=0;int cached=unc_heatmap_get(cells,&generation);
  if(!cached){Dvar_SetFromStringByName("ub_unc_zm_heat_ready","0");visible=0;}
  else if(!visible||generation!=published){
   const char*hex="0123456789abcdef";char key[40],row[73];
   for(int y=0;y<18;++y){for(int x=0;x<36;++x){U8 v=cells[y*36+x];row[x*2]=hex[v>>4];row[x*2+1]=hex[v&15];}row[72]=0;
    decimal(text(key,"ub_unc_zm_heat_"),(U32)y);Dvar_SetFromStringByName(key,row);
   }
   published=generation;visible=1;setnum("ub_unc_zm_heat_generation",generation);Dvar_SetFromStringByName("ub_unc_zm_heat_ready","1");
  }
 }else{visible=0;}
 if(!globe_on())globe_release();
}
int unc_globe_complete(void){return globe_on()?1:native_population_complete();}
int unc_globe_bandwidth(void){return globe_on()?0:native_bandwidth_test();}
int unc_globe_ready(void){if(globe_on()){if(globe_ready&&globe_owned&&Sys_IsMainThread())native_heat_image=globe_image;return globe_ready;}return native_population_ready();}
void unc_globe_generate(void){
 if(active){globe_release();return;}
 if(!globe_on()){globe_release();native_population_generate();return;}
 if(!Sys_IsMainThread())return;
 /* RPL section relocation need not retain a variable's large alignment. */
 globe_pixels=(U8*)(((__UINTPTR_TYPE__)globe_storage+8191)&~(__UINTPTR_TYPE__)8191);
 U8*source=native_image_register("playlistpop",0,3);
 /* GX2Surface: dim,width,height,depth,mips,format. Native generator clears
  * 4 MiB unconditionally, so only the proven 1024-square RGBA8 asset qualifies. */
 if(!source||globe_word(source,4)!=1024||globe_word(source,8)!=1024||
    (globe_word(source,0x14)&0x3f)!=0x1a||
    *(unsigned short*)(source+0xa4)!=1024||*(unsigned short*)(source+0xa6)!=1024){
  globe_release();Dvar_SetFromStringByName("ub_unc_globe_status","stock texture unavailable");return;
 }
 U8 cells[648];U32 generation=0;
 int cached=unc_heatmap_get(cells,&generation);if(!cached)for(int i=0;i<648;++i)cells[i]=0;
 int changed=!globe_ready||globe_source!=source||globe_source_pixels!=globe_word(source,0x24);
 for(int i=0;i<648;++i)if(cells[i]!=globe_last[i])changed=1;
 if(changed){
  for(int i=0;i<328;++i)globe_image[i]=source[i];
  globe_set(globe_image,0x10,1);globe_set(globe_image,0x28,0);globe_set(globe_image,0x2c,0);
  globe_set(globe_image,0x30,1); /* same linear tile mode as retail generator */
  GX2CalcSurfaceSizeAndAlignment(globe_image);
  if(globe_word(globe_image,0x20)!=GLOBE_BYTES||globe_word(globe_image,0x3c)!=1024){globe_release();return;}
  globe_set(globe_image,0x24,(U32)(__UINTPTR_TYPE__)globe_pixels);
  globe_set(globe_image,0xb0,(U32)(__UINTPTR_TYPE__)globe_pixels);
  GX2InitTextureRegs(globe_image);
  globe_encode(globe_zip,cells);
  native_population_internal(globe_image,globe_zip);
  globe_soften(globe_pixels,cells);
  DCFlushRange(globe_pixels,GLOBE_BYTES);
  /* Retail UI_GeneratePlaylistPopulationTexture ends with DCFlushRange.
     Do not emit GX2 commands from LUI layout or error recovery. */
  for(int i=0;i<648;++i)globe_last[i]=cells[i];
  globe_source=source;globe_source_pixels=globe_word(source,0x24);globe_ready=1;
  setnum("ub_unc_globe_generation",generation);
 }
 if(!globe_owned||native_heat_image!=globe_image){globe_previous=native_heat_image;globe_owned=1;}
 native_heat_image=globe_image;
 Dvar_SetFromStringByName("ub_unc_globe_status",cached?"UNC dots":"waiting for UNC activity");
}
