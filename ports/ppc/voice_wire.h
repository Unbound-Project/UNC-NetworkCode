#ifndef UNC_VOICE_WIRE_H
#define UNC_VOICE_WIRE_H
#ifdef __cplusplus
extern "C" {
#endif
#include "endpoint.h"
/* Start at v, after the OOB prefix. This adapter converts a little-endian
 * wire mask to a big-endian native mask (dir=1) or back (dir=0). */
int voice_kind(const U8*,U32);
int voice_convert(U8*,U32,const U8*,U32,int,U32*);
#ifdef __cplusplus
}
#endif
#endif
