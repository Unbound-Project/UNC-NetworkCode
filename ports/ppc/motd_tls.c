/* F144: a TLS 1.2 client of the engine's own for the message of the day (unc_motd.c), on BearSSL 0.6 (bearssl.org, MIT;
   the archive's SHA-256 is 6705bba1714961b41a728dfc5debbe348d2966c117649392f8c8139efc83ff14).

   Why. connect.unc-bo2.fun has an ECDSA certificate and takes only TLS 1.3 and TLS 1.2 with ECDHE-ECDSA. A Wii U's own
   TLS (nlibcurl on NSSL) cannot finish that handshake: every console log that asked for the message has curl's 35
   (2026-12-05). The owner chose this over a change at the server (2026-12-06: "yes build it in go for it").

   What it is. One HTTPS GET over a byte stream the caller gives it (two callbacks). TLS 1.2 only; ECDHE with an ECDSA or
   an RSA certificate; AES-128 or AES-256 in GCM; the curves P-256, P-384, P-521. The server's chain is checked in full
   against two roots carried here (motd_anchors.inc: ISRG Root X2 and ISRG Root X1), the name against the host asked for,
   the dates against the clock the caller gives. Nothing is sent but the request below: no cookie, no token, no player.

   What it is not. Not a general web client: one request, one answer of at most MOTD_TLS_ANSWER bytes, a Content-Length
   answer only, no redirect, no renegotiation asked for, no session kept. Portable C: the engine and a PC both build it
   (f144_motd_tls_host.c asks the real server from a PC). One caller at a time: its state is static. */
#include "bearssl.h"
#include "motd_anchors.inc"
#include "motd_tls.h"

enum{MOTD_TLS_ANSWER=4096};
static br_ssl_client_context motd_sc;
static br_x509_minimal_context motd_xc;
static br_sslio_context motd_ioc;
static unsigned char motd_iobuf[BR_SSL_BUFSIZE_MONO];
static char motd_answer_bytes[MOTD_TLS_ANSWER];

static int motd_low_read(void*p,unsigned char*b,size_t n){const MotdTlsIo*io=p;return io->recv(io->ctx,b,n>0x4000?0x4000:(int)n);}
static int motd_low_write(void*p,const unsigned char*b,size_t n){const MotdTlsIo*io=p;return io->send(io->ctx,b,n>0x4000?0x4000:(int)n);}
static char*motd_tls_put(char*p,const char*s){while(*s)*p++=*s++;return p;}
/* The request. 0 with *http and the body, or: MOTD_TLS_HTTP_* above; -20 the host name was refused; 1000 + BearSSL's error
   when the handshake or the transfer failed (1031 the stream ended or timed out, 1054 a certificate's dates against the
   clock given, 1056 the name, 1062 the chain does not end at a carried root; bearssl_ssl.h and bearssl_x509.h list them). */
int motd_tls_get(const MotdTlsIo*io,const char*host,const char*path,const unsigned char*seed,unsigned seed_len,
                 unsigned days,unsigned seconds,long*http,char*body,unsigned cap,unsigned*used){
 static const uint16_t suites[]={BR_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256,BR_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256,
                                 BR_TLS_ECDHE_ECDSA_WITH_AES_256_GCM_SHA384,BR_TLS_ECDHE_RSA_WITH_AES_256_GCM_SHA384};
 *http=0;*used=0;
 br_ssl_client_zero(&motd_sc);
 br_ssl_engine_set_versions(&motd_sc.eng,BR_TLS12,BR_TLS12);
 br_x509_minimal_init(&motd_xc,&br_sha256_vtable,motd_anchors,sizeof motd_anchors/sizeof*motd_anchors);
 br_ssl_engine_set_suites(&motd_sc.eng,suites,sizeof suites/sizeof*suites);
 br_ssl_engine_set_rsavrfy(&motd_sc.eng,&br_rsa_i31_pkcs1_vrfy);
 br_ssl_engine_set_ec(&motd_sc.eng,&br_ec_prime_i31);
 br_ssl_engine_set_ecdsa(&motd_sc.eng,&br_ecdsa_i31_vrfy_asn1);
 br_x509_minimal_set_rsa(&motd_xc,&br_rsa_i31_pkcs1_vrfy);
 br_x509_minimal_set_ecdsa(&motd_xc,&br_ec_prime_i31,&br_ecdsa_i31_vrfy_asn1);
 br_ssl_engine_set_hash(&motd_sc.eng,br_sha256_ID,&br_sha256_vtable);br_x509_minimal_set_hash(&motd_xc,br_sha256_ID,&br_sha256_vtable);
 br_ssl_engine_set_hash(&motd_sc.eng,br_sha384_ID,&br_sha384_vtable);br_x509_minimal_set_hash(&motd_xc,br_sha384_ID,&br_sha384_vtable);
 br_ssl_engine_set_hash(&motd_sc.eng,br_sha512_ID,&br_sha512_vtable);br_x509_minimal_set_hash(&motd_xc,br_sha512_ID,&br_sha512_vtable);
 br_ssl_engine_set_x509(&motd_sc.eng,&motd_xc.vtable);
 br_ssl_engine_set_prf_sha256(&motd_sc.eng,&br_tls12_sha256_prf);
 br_ssl_engine_set_prf_sha384(&motd_sc.eng,&br_tls12_sha384_prf);
 br_ssl_engine_set_gcm(&motd_sc.eng,&br_sslrec_in_gcm_vtable,&br_sslrec_out_gcm_vtable);
 br_ssl_engine_set_aes_ctr(&motd_sc.eng,&br_aes_ct_ctr_vtable);
 br_ssl_engine_set_ghash(&motd_sc.eng,&br_ghash_ctmul32);
 br_x509_minimal_set_time(&motd_xc,days,seconds);
 br_ssl_engine_set_buffer(&motd_sc.eng,motd_iobuf,sizeof motd_iobuf,0);
 br_ssl_engine_inject_entropy(&motd_sc.eng,seed,seed_len);
 if(!br_ssl_client_reset(&motd_sc,host,0))return -20;
 br_sslio_init(&motd_ioc,&motd_sc.eng,motd_low_read,(void*)io,motd_low_write,(void*)io);
 {char req[320];char*p=motd_tls_put(req,"GET ");
  unsigned room=0;while(path[room])++room;{unsigned h=0;while(host[h])++h;room+=h;}
  if(room>180)return -20;
  p=motd_tls_put(p,path);p=motd_tls_put(p," HTTP/1.1\r\nHost: ");p=motd_tls_put(p,host);
  p=motd_tls_put(p,"\r\nUser-Agent: Unbound-UNC/MOTD1\r\nAccept: text/plain\r\nConnection: close\r\n\r\n");
  if(br_sslio_write_all(&motd_ioc,req,(size_t)(p-req))<0||br_sslio_flush(&motd_ioc)<0)return 1000+br_ssl_engine_last_error(&motd_sc.eng);}
 unsigned got=0;int parsed=-21;
 while(got<sizeof motd_answer_bytes){
  int n=br_sslio_read(&motd_ioc,motd_answer_bytes+got,sizeof motd_answer_bytes-got);
  if(n<=0)break;
  got+=(unsigned)n;
  parsed=motd_http_parse(motd_answer_bytes,got,http,body,cap,used);
  if(!parsed)break;                                               /* the whole answer is here: the rest of the stream does not matter */
  if(parsed==-22||parsed==-23)break;
 }
 if(parsed){
  int e=br_ssl_engine_last_error(&motd_sc.eng);
  *http=0;*used=0;
  return e&&e!=BR_ERR_IO?1000+e:got?parsed:1000+(e?e:BR_ERR_IO);  /* a TLS failure says so; an answer that was cut or wrong says what was wrong with it */
 }
 return 0;
}
