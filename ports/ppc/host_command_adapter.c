#include "host_usercmd.h"
/* Explicit Cafe storage, independent of the compiler running offline tests.
   PC lastInput is consumed by the wire decoder but has no Cafe counterpart.
   It never aliases Cafe gunPitch. It does not affect delta keys or field sizes. */
static U32 get32(const U8*p){return (U32)p[0]<<24|(U32)p[1]<<16|(U32)p[2]<<8|p[3];}
static unsigned short get16(const U8*p){return (unsigned short)((U32)p[0]<<8|p[1]);}
static void put32(U8*p,U32 v){for(int i=0;i<4;++i)p[i]=(U8)(v>>(24-i*8));}
static void put16(U8*p,U32 v){p[0]=(U8)(v>>8);p[1]=(U8)v;}
void host_command_from_cafe(const U8*p,HostCmd*c){
 *c=(HostCmd){0};c->time=get32(p);
 for(int i=0;i<2;++i)c->buttons[i]=get32(p+4+i*4);
 for(int i=0;i<3;++i){c->angles[i]=get32(p+12+i*4);c->weapon[i]=get32(p+24+i*4);c->location[i]=p[60+i];}
 for(int i=0;i<5;++i)c->move[i]=p[36+i];
 c->charge_ent=get16(p+52);c->charge_dist=p[54];
 c->damage[0]=get16(p+56);c->damage[1]=get16(p+58);c->airburst=get16(p+64);
}
void host_command_to_cafe(const HostCmd*c,U8*p){
 for(int i=0;i<68;++i)p[i]=0;
 put32(p,c->time);for(int i=0;i<2;++i)put32(p+4+i*4,c->buttons[i]);
 for(int i=0;i<3;++i){put32(p+12+i*4,c->angles[i]);put32(p+24+i*4,c->weapon[i]);p[60+i]=c->location[i];}
 for(int i=0;i<5;++i)p[36+i]=c->move[i];
 /* A PC has no independent Wiimote aim: gun direction follows view direction. */
 put16(p+42,c->angles[0]);put16(p+44,c->angles[1]);p[50]=2;p[51]=0xa7; /* Local marker: finalize absolute gun angles in ClientThink. */
 put16(p+52,c->charge_ent);p[54]=c->charge_dist;
 put16(p+56,c->damage[0]);put16(p+58,c->damage[1]);put16(p+64,c->airburst);
}
