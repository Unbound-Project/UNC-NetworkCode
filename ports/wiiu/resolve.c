#include "endpoint.h"
typedef __SIZE_TYPE__ Size;
extern int OSDynLoad_Acquire(const char*,U32*),OSDynLoad_FindExport(U32,int,const char*,void*);
extern void OSDynLoad_Release(U32);
extern void *curl_easy_init(void);
extern int curl_easy_setopt(void*,int,...),curl_easy_getinfo(void*,int,...);
extern void curl_easy_cleanup(void*);
extern int NSSLCreateContext(int),NSSLDestroyContext(int);
typedef struct { char *name,**aliases; int family,length; U8 **addresses; } Host;
extern Host*gethostbyname(const char*);
#include "roots.inc"
static U8 thread[4096] __attribute__((aligned(64))),stack[65536] __attribute__((aligned(64))),event[64] __attribute__((aligned(64)));
static U32 core,started;
static int(*create)(void*,int(*)(int,void*),int,void*,void*,U32,int,unsigned short),(*resume)(void*);
static void(*init)(void*,int,int),(*signal)(void*),(*wait)(void*);
static char request[768],body[1024];static U32 used;
static volatile U32 done,busy,cancel;
static Endpoint resolved;static U8 address[4];static const char *error;
static int load(const char*n,U32*h){return !OSDynLoad_Acquire(n,h);}
static int sym(U32 h,const char*n,void*p){return !OSDynLoad_FindExport(h,0,n,p);}
static Size receive(char*p,Size size,Size count,void*unused){
 (void)unused;if(__atomic_load_n(&cancel,__ATOMIC_ACQUIRE)||!size||count>(sizeof(body)-1-used)/size)return 0;
 Size n=size*count;for(Size i=0;i<n;++i){if(!p[i])return 0;body[used+i]=p[i];}used+=(U32)n;body[used]=0;return n;
}
static int progress(void*p,double a,double b,double c,double d){(void)p;(void)a;(void)b;(void)c;(void)d;return __atomic_load_n(&cancel,__ATOMIC_ACQUIRE)!=0;}
static int fetch(void){
 U32 curl=0,net=0;int ctx=-1,ok=0;void*easy=0;int(*perform)(void*)=0,(*add_root)(int,const U8*,int,int)=0;
 error="HTTP networking API unavailable";used=0;body[0]=0;
 if(!load("nlibcurl.rpl",&curl)||!sym(curl,"curl_easy_perform",&perform))goto finish;
 if(endpoint_url(request)==2){
  error="HTTPS trust setup failed";
  if(!load("nsysnet.rpl",&net)||!sym(net,"NSSLAddServerPKIExternal",&add_root))goto finish;
  ctx=NSSLCreateContext(0);if(ctx<0)goto finish;int roots=0;
  for(U32 i=0;i<sizeof(bridge_roots)/sizeof(*bridge_roots);++i)if(add_root(ctx,bridge_roots[i].bytes,bridge_roots[i].size,0)>=0)++roots;
  if(!roots)goto finish;
 }
 error="HTTP option unsupported";easy=curl_easy_init();if(!easy)goto finish;
 #define OPT(k,v) do{if(curl_easy_setopt(easy,k,v))goto finish;}while(0)
 OPT(10002,request);OPT(10018,"Unbound-DirectConnect/DC1");OPT(20011,receive);OPT(10001,(void*)0);
 OPT(52,0L);OPT(10004,"");OPT(13,12L);OPT(78,5L);
 /* Do not set NOSIGNAL: this option previously failed on physical Cafe. */
 if(ctx>=0){OPT(210,(long)ctx);OPT(211,7L);}
 OPT(43,0L);OPT(20056,progress);OPT(10057,(void*)0);
 #undef OPT
 {int rc=perform(easy);long http=0;curl_easy_getinfo(easy,0x200002,&http);
  error=rc==6?"HTTP hostname resolution failed":rc==28?"HTTP lookup timed out":"HTTP lookup failed (maximum response 1023 bytes)";
  if(rc)goto finish;error="HTTP endpoint must return status 200";if(http!=200)goto finish;
 }
 ok=1;
 finish:if(easy)curl_easy_cleanup(easy);if(ctx>=0)NSSLDestroyContext(ctx);if(net)OSDynLoad_Release(net);if(curl)OSDynLoad_Release(curl);return ok;
}
static int worker(int arg,void*p){
 (void)arg;(void)p;for(;;){wait(event);error=0;
  const char*source=request;if(endpoint_url(request)){if(!fetch())goto completed;source=body;}
  if(!endpoint_parse(source,&resolved)){error="Expected one IPv4/hostname[:port]; HTTP body must contain that endpoint";goto completed;}
  if(!endpoint_ipv4(resolved.host,address)){
   int numeric=1;for(U32 i=0;resolved.host[i];++i)if((resolved.host[i]<'0'||resolved.host[i]>'9')&&resolved.host[i]!='.')numeric=0;
   if(numeric){error="Invalid or non-unicast IPv4 address";goto completed;}
   Host*h=gethostbyname(resolved.host);
   if(!h||h->family!=2||h->length!=4||!h->addresses||!h->addresses[0]){error="Game hostname has no IPv4 address";goto completed;}
   for(int i=0;i<4;++i)address[i]=h->addresses[0][i];
   if(!address[0]||address[0]>=224){error="Game DNS returned a non-unicast IPv4 address";goto completed;}
  }
  completed:__atomic_store_n(&done,1,__ATOMIC_RELEASE);
 }return 0;
}
int resolve_start(const char*s){
 if(busy)return 0;U32 n=0;while(s[n]){if(n>=sizeof(request)-1)return 0;++n;}
 if(!started){
  if(!core&&!load("coreinit.rpl",&core))return 0;
  if(!sym(core,"OSCreateThread",&create)||!sym(core,"OSResumeThread",&resume)||!sym(core,"OSInitEvent",&init)||!sym(core,"OSSignalEvent",&signal)||!sym(core,"OSWaitEvent",&wait))return 0;
  init(event,0,1);if(!create(thread,worker,0,0,stack+sizeof(stack),sizeof(stack),20,7))return 0;
  started=1;resume(thread);
 }
 for(U32 i=0;i<=n;++i)request[i]=s[i];busy=1;__atomic_store_n(&cancel,0,__ATOMIC_RELEASE);__atomic_store_n(&done,0,__ATOMIC_RELEASE);signal(event);return 1;
}
int resolve_take(Endpoint*e,U8 ip[4],const char**failure){
 if(!busy||!__atomic_load_n(&done,__ATOMIC_ACQUIRE))return 0;
 *failure=__atomic_load_n(&cancel,__ATOMIC_ACQUIRE)?"Direct connect cancelled":error;
 if(!*failure){*e=resolved;for(int i=0;i<4;++i)ip[i]=address[i];}
 busy=0;return 1;
}
void resolve_cancel(void){__atomic_store_n(&cancel,1,__ATOMIC_RELEASE);}
