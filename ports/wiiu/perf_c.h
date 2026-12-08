/* Stage timers set from our own C code (F92). The RPL build defines UB_PERF; the host tests do not, so there
   the two macros vanish and the code under test is unchanged. A timer costs nothing unless the profiler is
   recording at level 1 or above. */
#ifndef UB_PERF_C_H
#define UB_PERF_C_H
#ifdef UB_PERF
#include "perf_slots.h"
extern unsigned perf_c_begin(void);
extern void perf_c_end(unsigned,int);
#define PERF_BEGIN(v) unsigned v=perf_c_begin()
#define PERF_END(v,slot) perf_c_end(v,slot)
#else
#define PERF_BEGIN(v) ((void)0)
#define PERF_END(v,slot) ((void)0)
#endif
#endif
