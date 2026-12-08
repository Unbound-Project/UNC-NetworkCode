/* F144: reading the one HTTP answer the engine's own TLS client takes (motd_tls.c). No TLS in here, so a host test can
   build it alone (test_motd_http.c). */
#include "motd_tls.h"
static int motd_lower(int c){return c>='A'&&c<='Z'?c+32:c;}
/* does the header line at r[at] (n bytes in all) begin with this lower-case name and a colon? then where its value begins, else 0 */
static unsigned motd_header(const char*r,unsigned at,unsigned n,const char*name){
 unsigned i=0;for(;name[i];++i)if(at+i>=n||motd_lower((unsigned char)r[at+i])!=name[i])return 0;
 if(at+i>=n||r[at+i]!=':')return 0;
 at+=i+1;while(at<n&&(r[at]==' '||r[at]=='\t'))++at;return at;
}
/* An HTTP/1.x answer, whole: the status, and for a 200 the Content-Length body, which must all be there and fit.
   0, or MOTD_TLS_HTTP_*: -21 not an answer or its head never ended, -22 a 200 without a usable Content-Length (a chunked
   answer is one), -23 a body longer than the caller takes, -24 a body that did not all arrive. */
int motd_http_parse(const char*r,unsigned n,long*http,char*body,unsigned cap,unsigned*used){
 *http=0;*used=0;
 if(n<12||r[0]!='H'||r[1]!='T'||r[2]!='T'||r[3]!='P'||r[4]!='/'||r[5]!='1'||r[6]!='.'||r[7]<'0'||r[7]>'9'||r[8]!=' ')return -21;
 long status=0;for(unsigned i=9;i<12;++i){if(r[i]<'0'||r[i]>'9')return -21;status=status*10+(r[i]-'0');}
 unsigned line=0;while(line+1<n&&!(r[line]=='\r'&&r[line+1]=='\n'))++line;
 if(line+1>=n)return -21;
 unsigned at=line+2,length=0;int have=0,chunked=0;
 for(;;){
  if(at+1>=n)return -21;                                           /* the head never ended */
  if(r[at]=='\r'&&r[at+1]=='\n'){at+=2;break;}
  unsigned v=motd_header(r,at,n,"content-length");
  if(v){unsigned d=0;length=0;while(v<n&&r[v]>='0'&&r[v]<='9'&&d<8){length=length*10+(unsigned)(r[v]-'0');++v;++d;}have=d>0&&d<8&&v<n&&(r[v]=='\r'||r[v]==' ');}
  if(motd_header(r,at,n,"transfer-encoding"))chunked=1;
  while(at+1<n&&!(r[at]=='\r'&&r[at+1]=='\n'))++at;
  if(at+1>=n)return -21;
  at+=2;
 }
 *http=status;
 if(status!=200)return 0;
 if(!have||chunked)return -22;
 if(length>cap)return -23;
 if(n-at<length)return -24;
 for(unsigned i=0;i<length;++i)body[i]=r[at+i];
 *used=length;return 0;
}
