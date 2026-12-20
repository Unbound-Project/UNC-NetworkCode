#include "host_usercmd.h"
/* Mirrors PC MSG_ReadDeltaUsercmdKey's unchanged, short and full branches.
   Byte reads share readcount with bit storage; this is NOT a flat bit stream.
   No Wii U-platform usercmd block is accepted in UNC host mode. */
static U32 byte(HostReader*r){if(r->read>=r->size){r->error=1;return 0;}return r->data[r->read++];}
static U32 bits(HostReader*r,U32 n){U32 v=0;for(U32 i=0;i<n;++i){if(!(r->bit&7)){if(r->read>=r->size){r->error=1;return 0;}r->bit=r->read++*8;}if(r->bit/8>=r->size){r->error=1;return 0;}v|=(U32)((r->data[r->bit/8]>>(r->bit&7))&1)<<i;++r->bit;}return v;}
static U32 shortle(HostReader*r){U32 a=byte(r);return a|(byte(r)<<8);}
static U32 longle(HostReader*r){U32 a=shortle(r);return a|(shortle(r)<<16);}
static U32 keyshort(HostReader*r,U32 k,U32 old){return bits(r,1)?(shortle(r)^k)&65535:old;}
static U32 keybyte(HostReader*r,U32 k,U32 old){return bits(r,1)?(byte(r)^k)&255:old;}
static U32 keybits(HostReader*r,U32 k,U32 old,U32 n){if(!bits(r,1))return old;return bits(r,n)^(k&(n==32?~0u:(1u<<n)-1));}
static void fields(HostReader*r,U32 k,HostCmd*c){
 for(int i=0;i<2;++i)c->angles[i]=keyshort(r,k,c->angles[i]);
 for(int i=0;i<5;++i)c->move[i]=(U8)keybyte(r,k,c->move[i]);
 c->last_input=(unsigned short)keyshort(r,k,c->last_input);
 for(int i=0;i<2;++i)c->damage[i]=(unsigned short)keyshort(r,k,c->damage[i]);
}
int host_read_pc_command(HostReader*r,U32 key,const HostCmd*prev,HostCmd*out){
 if(!r||!prev||!out||!r->data||r->error||r->size>0x100000||r->read>r->size||r->bit>r->size*8)return 0;
 HostCmd c=*prev;c.time=bits(r,1)?prev->time+byte(r):longle(r);
 if(bits(r,1)!=(key&1)){
  c.buttons[0]&=0x7fffffffu;
  int full=bits(r,1)!=(key&1);U32 k=full?key:key^c.time;
  U32 high=bits(r,1)^(k&1);fields(r,k,&c);
  if(full){
   k=key^c.time;c.angles[2]=keyshort(r,k,c.angles[2]);
   for(int i=0;i<2;++i)c.buttons[i]=keybits(r,k,prev->buttons[i],32);
   for(int i=0;i<3;++i)c.weapon[i]=keybits(r,k,c.weapon[i],26);
   if(c.buttons[0]&0x8000)for(int i=0;i<3;++i)c.location[i]=(U8)keybyte(r,k,c.location[i]);
   if(bits(r,1)){c.charge_ent=(unsigned short)keybits(r,k,c.charge_ent,10);c.charge_dist=(U8)keybits(r,k,c.charge_dist,8);}
   if(c.buttons[1]&0x1000)c.airburst=(unsigned short)keybits(r,k,c.airburst,16);
  }
  if(high)c.buttons[0]|=0x80000000u;
 }
 if(r->error)return 0;*out=c;return 1;
}
