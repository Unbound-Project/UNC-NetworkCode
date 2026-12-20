/* Exact rational conversion. No floating point runtime, rounding or type relabel. */
static int numeric(int t){return (t>=0&&t<=3)||t==5||t==6;}
static U32 mask32(U32 n){return n==32?0xffffffffu:(1u<<n)-1;}
static void write_bits(U8*p,U32 off,U32 n,U32 value){off+=384;for(U32 i=0;i<n;++i){U32 k=off+i;U8 mask=(U8)(1u<<(k&7));p[k>>3]=(U8)((p[k>>3]&~mask)|((value>>i&1)?mask:0));}}
static int numeric_value(Audit*a,const DdlMember*s,const DdlMember*d,U32 raw,U32*out){
 U32 sn=(U32)(s->size/s->arraySize),dn=(U32)(d->size/d->arraySize),mag=raw,neg=0;int frac=0;
 if(!sn||sn>32||!dn||dn>32)return fail(a,"numeric_width",s->name);
 if(s->type==3&&(raw&(1u<<(sn-1)))){neg=1;mag=(0u-raw)&mask32(sn);}
 if(s->type==6){if(s->rangeLimit<0||s->rangeLimit>30)return fail(a,"fixedpoint_scale",s->name);frac=s->rangeLimit;}
 if(s->type==5){
  if(sn!=32)return fail(a,"float_width",s->name);
  U32 e=(raw>>23)&255;neg=raw>>31;mag=raw&0x7fffff;
  if(e==255)return fail(a,"nonfinite_float",s->name);
  if(!e){if(mag)return fail(a,"subnormal_float",s->name);neg=0;}
  else{mag|=0x800000;frac=150-(int)e;}
 }
 if(!mag){*out=0;return 1;}
 while(frac>0&&!(mag&1)){mag>>=1;--frac;}
 if(d->type==5){
  if(dn!=32)return fail(a,"float_width",s->name);
  U32 high=0;for(U32 v=mag;v>>1;v>>=1)++high;
  int e=(int)high-frac+127;if(e<=0||e>=255)return fail(a,"float_range",s->name);
  U32 mant=mag;if(high>23){U32 shift=high-23;if(mag&mask32(shift))return fail(a,"numeric_precision_loss",s->name);mant>>=shift;}else mant<<=23-high;
  *out=(neg<<31)|((U32)e<<23)|(mant&0x7fffff);return 1;
 }
 int destfrac=0;if(d->type==6){if(d->rangeLimit<0||d->rangeLimit>30)return fail(a,"fixedpoint_scale",s->name);destfrac=d->rangeLimit;}
 int shift=destfrac-frac;
 if(shift>=32)return fail(a,"numeric_overflow",s->name);
 if(shift>0){if(mag>(0xffffffffu>>shift))return fail(a,"numeric_overflow",s->name);mag<<=shift;}
 if(shift<0){if(shift<=-32||(mag&mask32((U32)-shift)))return fail(a,"numeric_precision_loss",s->name);mag>>=-shift;}
 if(d->type==3){U32 limit=1u<<(dn-1);if(mag>(neg?limit:limit-1))return fail(a,"signed_range",s->name);*out=(neg?0u-mag:mag)&mask32(dn);}
 else{if(neg)return fail(a,"negative_to_unsigned",s->name);if(mag>mask32(dn))return fail(a,"numeric_overflow",s->name);*out=mag;}
 return 1;
}
