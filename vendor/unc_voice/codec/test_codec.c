
#include <stdio.h>
#include <string.h>
__declspec(dllimport) void * __cdecl UNCCodec_Create(int);
__declspec(dllimport) void __cdecl UNCCodec_Destroy(void*);
__declspec(dllimport) int __cdecl UNCCodec_Encode(void*,short*,char*);
__declspec(dllimport) int __cdecl UNCCodec_Decode(void*,char*,int,short*);
int main(){
 void*e=UNCCodec_Create(1),*d=UNCCodec_Create(0); int n,i,size; long energy=0;
 char packet[255]; short pcm[160]; struct {unsigned before;short pcm[160];unsigned after;} out;
 if(!e||!d)return 1;
 for(n=0;n<500;n++){
 for(i=0;i<160;i++)pcm[i]=(i%20<10)?3000:-3000;
 size=UNCCodec_Encode(e,pcm,packet);if(size<1||size>255)return 2;
 out.before=0x12345678;out.after=0x12345678;
 if(UNCCodec_Decode(d,packet,size,out.pcm)!=0)return 3;
 if(out.before!=0x12345678||out.after!=0x12345678)return 4;
 for(i=0;i<160;i++)energy+=out.pcm[i]<0?-out.pcm[i]:out.pcm[i];
 }
 if(UNCCodec_Decode(d,packet,0,out.pcm)!=-1||UNCCodec_Decode(d,packet,256,out.pcm)!=-1)return 5;
 UNCCodec_Destroy(e);UNCCodec_Destroy(d);
 printf("PASS: 500 Speex NB roundtrips; PCM bounds and invalid sizes; energy %ld\n",energy);
 return energy>1000?0:6;
}
