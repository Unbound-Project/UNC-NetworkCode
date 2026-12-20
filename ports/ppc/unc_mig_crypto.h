#ifndef UNC_MIG_CRYPTO_H
#define UNC_MIG_CRYPTO_H
/* ---- SHA-256 and HMAC (FIPS 180-4, RFC 2104); the test checks them against the vectors' tags ---- */
typedef struct{U32 h[8],used,total;U8 block[64];}Sha;
static const U32 sha_k[64]={
 0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
 0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
 0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
 0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
static U32 ror(U32 x,int n){return x>>n|x<<(32-n);}
static void sha_block(Sha*s,const U8*p){
 U32 w[64],v[8];
 for(int i=0;i<16;++i)w[i]=(U32)p[4*i]<<24|(U32)p[4*i+1]<<16|(U32)p[4*i+2]<<8|p[4*i+3];
 for(int i=16;i<64;++i)w[i]=w[i-16]+(ror(w[i-15],7)^ror(w[i-15],18)^w[i-15]>>3)+w[i-7]+(ror(w[i-2],17)^ror(w[i-2],19)^w[i-2]>>10);
 for(int i=0;i<8;++i)v[i]=s->h[i];
 for(int i=0;i<64;++i){
  U32 a=v[0],e=v[4];
  U32 t1=v[7]+(ror(e,6)^ror(e,11)^ror(e,25))+((e&v[5])^(~e&v[6]))+sha_k[i]+w[i];
  U32 t2=(ror(a,2)^ror(a,13)^ror(a,22))+((a&v[1])^(a&v[2])^(v[1]&v[2]));
  for(int j=7;j>0;--j)v[j]=v[j-1];
  v[4]+=t1;v[0]=t1+t2;
 }
 for(int i=0;i<8;++i)s->h[i]+=v[i];
}
static void sha_init(Sha*s){
 static const U32 start[8]={0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 for(int i=0;i<8;++i)s->h[i]=start[i];
 s->used=s->total=0;
}
static void sha_add(Sha*s,const U8*p,U32 n){
 s->total+=n;
 for(U32 i=0;i<n;++i){s->block[s->used++]=p[i];if(s->used==64){sha_block(s,s->block);s->used=0;}}
}
static void sha_end(Sha*s,U8*out){
 U32 bits_hi=s->total>>29,bits_lo=s->total<<3;U8 one=0x80,zero=0,length[8];
 sha_add(s,&one,1);while(s->used!=56)sha_add(s,&zero,1);
 for(int i=0;i<4;++i){length[i]=(U8)(bits_hi>>(24-8*i));length[4+i]=(U8)(bits_lo>>(24-8*i));}
 sha_add(s,length,8);
 for(int i=0;i<8;++i)for(int j=0;j<4;++j)out[4*i+j]=(U8)(s->h[i]>>(24-8*j));
}
/* HMAC-SHA256 over two pieces, cut to its first 16 bytes. The key is at most 64 bytes here (16), so it is only padded. */
static void hmac16(const U8*key,U32 key_bytes,const U8*a,U32 an,const U8*b,U32 bn,U8*out){
 Sha s;U8 pad[64],inner[32],full[32];
 for(U32 i=0;i<64;++i)pad[i]=(U8)((i<key_bytes?key[i]:0)^0x36);
 sha_init(&s);sha_add(&s,pad,64);sha_add(&s,a,an);if(bn)sha_add(&s,b,bn);sha_end(&s,inner);
 for(U32 i=0;i<64;++i)pad[i]=(U8)((i<key_bytes?key[i]:0)^0x5c);
 sha_init(&s);sha_add(&s,pad,64);sha_add(&s,inner,32);sha_end(&s,full);
 for(int i=0;i<16;++i)out[i]=full[i];
}

/* ---- bytes and text ---- */
static U32 rd32(const U8*p){return (U32)p[0]|(U32)p[1]<<8|(U32)p[2]<<16|(U32)p[3]<<24;}
static U64 rd64(const U8*p){return (U64)rd32(p)|(U64)rd32(p+4)<<32;}
static void wr32(U8*p,U32 v){p[0]=(U8)v;p[1]=(U8)(v>>8);p[2]=(U8)(v>>16);p[3]=(U8)(v>>24);}
static void wr64(U8*p,U64 v){wr32(p,(U32)v);wr32(p+4,(U32)(v>>32));}
static int same(const U8*a,const U8*b,U32 n){U32 d=0;for(U32 i=0;i<n;++i)d|=(U32)(a[i]^b[i]);return !d;}
#endif
