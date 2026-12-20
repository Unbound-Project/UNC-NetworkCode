/* F144: the three routines of <string.h> that BearSSL uses and the game does not give the engine (memcpy and memset are the
   game's own). Plain byte loops: none of them is on a path that matters for speed. */
typedef __SIZE_TYPE__ size_t;
void*memmove(void*d,const void*s,size_t n){
 unsigned char*a=d;const unsigned char*b=s;
 if(a<b)for(size_t i=0;i<n;++i)a[i]=b[i];
 else if(a>b)for(size_t i=n;i;--i)a[i-1]=b[i-1];
 return d;
}
int memcmp(const void*x,const void*y,size_t n){
 const unsigned char*a=x,*b=y;
 for(size_t i=0;i<n;++i)if(a[i]!=b[i])return a[i]<b[i]?-1:1;
 return 0;
}
size_t strlen(const char*s){size_t n=0;while(s[n])++n;return n;}
