#include "endpoint.h"
int endpoint_url(const char*s){
 const char*a="http://",*b="https://";unsigned i=0;
 while(a[i]&&s[i]==a[i])++i;if(!a[i])return 1;i=0;
 while(b[i]&&s[i]==b[i])++i;return !b[i]?2:0;
}
int endpoint_ipv4(const char*s,U8 out[4]){
 for(unsigned i=0;i<4;++i){unsigned n=0,d=0;
  while(*s>='0'&&*s<='9'){n=n*10+(*s++-'0');if(++d>3||n>255)return 0;}
  if(!d)return 0;out[i]=(U8)n;if(i<3){if(*s++!='.')return 0;}else if(*s)return 0;
 }
 return out[0]>0&&out[0]<224&&!(out[0]==169&&out[1]==254);
}
/* One endpoint only. No command syntax, userinfo, path, IPv6 or embedded whitespace. */
int endpoint_parse(const char*s,Endpoint*out){
 unsigned i=0,n=0;int colon=0;Endpoint e={{0},4976};
 if(!s)return 0;while(*s==' '||*s=='\t'||*s=='\r'||*s=='\n')++s;
 while(*s&&*s!=':'&&*s!=' '&&*s!='\r'&&*s!='\n'&&*s!='\t'){
  unsigned char c=(unsigned char)*s++;
  if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-')||i>=253)return 0;
  e.host[i++]=(char)c;
 }
 if(!i||e.host[0]=='-'||e.host[i-1]=='-'||e.host[0]=='.'||e.host[i-1]=='.')return 0;
 if(*s==':'){colon=1;++s;unsigned d=0;
  while(*s>='0'&&*s<='9'){n=n*10+(*s++-'0');if(++d>5||n>65535)return 0;}
  if(!d||!n)return 0;e.port=(unsigned short)n;
 }
 while(*s==' '||*s=='\t'||*s=='\r'||*s=='\n')++s;if(*s)return 0;
 (void)colon;*out=e;return 1;
}
