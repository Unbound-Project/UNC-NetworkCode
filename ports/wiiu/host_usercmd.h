#ifndef UNC_HOST_USERCMD_H
#define UNC_HOST_USERCMD_H
#include "endpoint.h"
/* PC wire values, independent of compiler/platform structure packing. */
typedef struct {U32 time,buttons[2],angles[3],weapon[3];U8 move[5];unsigned short last_input,damage[2],charge_ent,airburst;U8 charge_dist,location[3];} HostCmd;
typedef struct {const U8*data;U32 size,read,bit,error;} HostReader;
int host_read_pc_command(HostReader*,U32 key,const HostCmd*previous,HostCmd*out);
#endif
