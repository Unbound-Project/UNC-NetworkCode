#ifndef UNC_PORT_PROBE_H
#define UNC_PORT_PROBE_H
#include "port_target.h"
enum {
    UNC_PORT_WIDTH = 1, UNC_PORT_POINTER = 2, UNC_PORT_ENDIAN = 4,
    UNC_PORT_DECODE = 8, UNC_PORT_ENCODE = 16, UNC_PORT_TRUNCATION = 32
};
#ifdef __cplusplus
extern "C" {
#endif
unsigned unc_port_probe(void);
#ifdef __cplusplus
}
#endif
#endif
