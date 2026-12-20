#ifndef UNC_VOICE_WIRE_H
#define UNC_VOICE_WIRE_H
#ifdef __cplusplus
extern "C" {
#endif
#include "endpoint.h"
/* Body starts at v, not the OOB prefix. Both directions use Wii U's BE
 * recipient mask: current PC sends destination endian and reads source endian. */
int voice_kind(const U8*,U32);
int voice_convert(U8*,U32,const U8*,U32,int,U32*);
#ifdef __cplusplus
}
#endif
#endif
