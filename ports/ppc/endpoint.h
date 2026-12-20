#ifndef UB_ENDPOINT_H
#define UB_ENDPOINT_H
#ifdef __cplusplus
extern "C" {
#endif
typedef unsigned int U32;
typedef unsigned char U8;
typedef struct { char host[254]; unsigned short port; } Endpoint;
int endpoint_parse(const char *, Endpoint *);
int endpoint_ipv4(const char *, U8 [4]);
int endpoint_url(const char *);
#ifdef __cplusplus
}
#endif
#endif
