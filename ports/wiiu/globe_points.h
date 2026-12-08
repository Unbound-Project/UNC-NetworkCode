/* Retail consumes zlib: LE u32 count, {LE i16 lat*100, LE i16 lon*100,
 * u8 intensity} records. A zero-weight origin sorts first because retail skips
 * its first sorted point. A trailing byte prevents its Z_STREAM_END branch
 * from discarding the final real record. No network bytes become pointers. */
static unsigned globe_encode(unsigned char*out,const unsigned char*cells){
 unsigned n=1;for(unsigned i=0;i<648;++i)if(cells[i])++n;
 unsigned size=4+5*n+1;out[0]=0x78;out[1]=1;out[2]=1;
 out[3]=(unsigned char)size;out[4]=(unsigned char)(size>>8);
 out[5]=(unsigned char)~size;out[6]=(unsigned char)(~size>>8);
 unsigned char*p=out+7;p[0]=(unsigned char)n;p[1]=(unsigned char)(n>>8);p[2]=p[3]=0;p+=4;
 for(int i=-1;i<648;++i){
  if(i>=0&&!cells[i])continue;
  int lat=i<0?-9000:(-85+(i/36)*10)*100,lon=i<0?-18000:(-175+(i%36)*10)*100;
  *p++=(unsigned char)lat;*p++=(unsigned char)(lat>>8);*p++=(unsigned char)lon;*p++=(unsigned char)(lon>>8);*p++=i<0?0:cells[i];
 }
 *p++=0;unsigned a=1,b=0;for(unsigned i=0;i<size;++i){a=(a+out[7+i])%65521;b=(b+a)%65521;}
 unsigned sum=(b<<16)|a;*p++=(unsigned char)(sum>>24);*p++=(unsigned char)(sum>>16);*p++=(unsigned char)(sum>>8);*p++=(unsigned char)sum;
 return (unsigned)(p-out);
}
