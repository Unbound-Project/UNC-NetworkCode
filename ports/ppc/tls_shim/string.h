/* F144: the five routines BearSSL takes from <string.h>, for the engine's freestanding build. memcpy and memset are the
   game's own; memmove, memcmp and strlen are in motd_tls_libc.c. */
#ifndef UB_TLS_STRING_H
#define UB_TLS_STRING_H
#include <stddef.h>
void*memcpy(void*,const void*,size_t);
void*memmove(void*,const void*,size_t);
void*memset(void*,int,size_t);
int memcmp(const void*,const void*,size_t);
size_t strlen(const char*);
#endif
