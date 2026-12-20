/* Host test of motd_http.c (F144): the one HTTP answer the engine's own TLS client reads for the message of the day. The TLS
   itself is proven against the real server from a PC (f144_motd_tls_host.c); this is the reading of what comes out of it. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "motd_http.c"
static long http;static char body[601];static unsigned used;
static int read_n(const char*s,unsigned n){memset(body,'?',sizeof(body));http=-1;used=77;return motd_http_parse(s,n,&http,body,600,&used);}
static int read(const char*s){return read_n(s,(unsigned)strlen(s));}
int main(void){
 /* the server's answer as it is today: a 200 with its length among other headers */
 const char*real="HTTP/1.1 200 OK\r\nAlt-Svc: h3=\":443\"; ma=2592000\r\nCache-Control: no-store\r\nContent-Length: 14\r\nContent-Type: text/plain; charset=utf-8\r\nConnection: close\r\n\r\n6\nTitle\nA body";
 assert(!read(real)&&http==200&&used==14&&!memcmp(body,"6\nTitle\nA body",14)&&body[14]=='?');
 /* the header's name in any case, with or without the space; bytes after the body are not the body */
 assert(!read("HTTP/1.1 200 OK\r\ncontent-length:3\r\n\r\nabcdef")&&used==3&&!memcmp(body,"abc",3)&&body[3]=='?');
 assert(!read("HTTP/1.0 200 OK\r\nCONTENT-LENGTH:   2\r\n\r\nhi")&&http==200&&used==2);
 /* no announcement, and any other status: the status alone, no body taken */
 assert(!read("HTTP/1.1 204 No Content\r\nConnection: close\r\n\r\n")&&http==204&&!used);
 assert(!read("HTTP/1.1 404 Not Found\r\nContent-Length: 9\r\n\r\nnot found")&&http==404&&!used);
 assert(!read("HTTP/1.1 308 Permanent Redirect\r\nLocation: https://elsewhere/\r\n\r\n")&&http==308&&!used);
 /* while it is still arriving: not an answer yet (the caller reads on); a body that never all came stays cut */
 for(unsigned n=0;n<strlen(real);++n){int r=read_n(real,n);assert(r==-21||r==-24);assert(!used&&(r==-21?!http:http==200));}
 assert(read("HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nabc")==-24);
 /* a 200 the engine cannot take: no length, a chunked answer, a length that is not a number or absurd, a body over the limit */
 assert(read("HTTP/1.1 200 OK\r\nConnection: close\r\n\r\nabc")==-22);
 assert(read("HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\nContent-Length: 3\r\n\r\nabc")==-22);
 assert(read("HTTP/1.1 200 OK\r\nContent-Length: x\r\n\r\nabc")==-22&&read("HTTP/1.1 200 OK\r\nContent-Length: 123456789\r\n\r\nabc")==-22);
 assert(read("HTTP/1.1 200 OK\r\nContent-Length: -3\r\n\r\nabc")==-22&&read("HTTP/1.1 200 OK\r\nContent-Length: 3x\r\n\r\nabc")==-22);
 assert(read("HTTP/1.1 200 OK\r\nContent-Length: 601\r\n\r\n")==-23&&!used);
 {char big[700];int n=sprintf(big,"HTTP/1.1 200 OK\r\nContent-Length: 600\r\n\r\n");memset(big+n,'m',600);assert(!read_n(big,(unsigned)n+600)&&used==600&&body[599]=='m');}
 /* not an HTTP answer at all */
 assert(read("")==-21&&read("HTTP/2 200\r\n\r\n")==-21&&read("HTTP/1.1 2x0 OK\r\n\r\n")==-21&&read("SSH-2.0-OpenSSH\r\n\r\n")==-21&&read("HTTP/1.1 200")==-21);
 /* a header that only begins like the one looked for is not it */
 assert(read("HTTP/1.1 200 OK\r\nContent-Length-Hint: 3\r\n\r\nabc")==-22);
 puts("PASS: the message of the day's HTTP answer (F144): status and Content-Length body, 204 and other statuses, an answer still arriving, cut, chunked, without a length or over the limit, and what is not HTTP");
 return 0;
}
