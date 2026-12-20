#include "voice_wire.h"
int voice_kind(const U8*b,U32 n){
 if(!b||n<2||b[0]!='v')return 0;
 if(b[1]==0)return 1;
 if(b[1]=='t'&&n>=3&&b[2]==0)return 2;
 return 0;
}
/* Validate the entire packet before touching output or the stream clock.
 * dir=1 inserts native timestamps; dir=0 strips them. Non-overlapping buffers. */
int voice_convert(U8*out,U32 cap,const U8*in,U32 n,int dir,U32*clock){
 int kind=voice_kind(in,n);if(!out||!kind||!clock)return -1;
 if(kind==2){if(n!=4||in[3]>=18||cap<4)return -1;for(U32 i=0;i<4;++i)out[i]=in[i];return 4;}
 if(n<8||in[2]>=18||!in[7]||in[7]>40)return -1;
 /* UNC wire mask is always LE; native Wii U mask is BE. */
 U32 mask=dir?((U32)in[3]|(U32)in[4]<<8|(U32)in[5]<<16|(U32)in[6]<<24):((U32)in[3]<<24|(U32)in[4]<<16|(U32)in[5]<<8|in[6]);
 if(mask&~0x3ffffu)return -1;
 U32 at=8,total=8;
 for(U32 i=0;i<in[7];++i){
  if(at>=n)return -1;U32 len=in[at];
  if(dir){if(!len||len>249||len+1>n-at)return -1;at+=len+1;total+=len+5;}
  else {if(len<6||len>=255||len>n-at)return -1;at+=len;total+=len-4;}
 }
 if(at!=n||total>cap)return -1;
 for(U32 i=0;i<8;++i)out[i]=in[i];for(int j=0;j<4;++j)out[3+j]=in[6-j];at=8;U32 pos=8,t=*clock;
 for(U32 i=0;i<in[7];++i){U32 len=in[at++],s=dir?len:len-5;
  out[pos++]=(U8)(dir?s+5:s);
  if(dir){t+=20;for(int j=3;j>=0;--j)out[pos++]=(U8)(t>>(8*j));}
  else at+=4;
  for(U32 j=0;j<s;++j)out[pos++]=in[at++];
 }
 if(dir)*clock=t;return (int)total;
}
