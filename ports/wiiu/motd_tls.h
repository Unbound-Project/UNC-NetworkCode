/* F144: the engine's own TLS client for the message of the day (motd_tls.c). */
#ifndef MOTD_TLS_H
#define MOTD_TLS_H
/* The byte stream: each sends or takes up to n bytes and answers how many (more than 0), or -1 when the stream ended, failed
   or the caller's time ran out. They wait as long as the caller lets them. */
typedef struct{int(*send)(void*ctx,const unsigned char*bytes,int n);int(*recv)(void*ctx,unsigned char*bytes,int n);void*ctx;}MotdTlsIo;
/* days: since January 1st, 0 AD (the proleptic Gregorian calendar; 719528 is January 1st, 1970); seconds: of that day. */
int motd_tls_get(const MotdTlsIo*io,const char*host,const char*path,const unsigned char*seed,unsigned seed_len,
                 unsigned days,unsigned seconds,long*http,char*body,unsigned cap,unsigned*used);
int motd_http_parse(const char*answer,unsigned n,long*http,char*body,unsigned cap,unsigned*used);
#endif
