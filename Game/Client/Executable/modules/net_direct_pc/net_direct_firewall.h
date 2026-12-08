// NOT RETAIL: the PC's own firewall in front of the direct transport (network
// roadmap part A), see net_direct_firewall.cpp.
//
// Plain C types only, as net_direct_socket.h: the implementation is compiled
// against the real Windows headers, the callers against full_prelude.h.
#pragma once

#include "client_not_retail.h"

#if BO2_NOT_RETAIL // NOT RETAIL: Windows Firewall check for the direct transport

#ifdef __cplusplus
extern "C" {
#endif

enum {
    NETDIRECT_FW_UNKNOWN = 0,    // not checked yet, or the firewall API failed (error says why)
    NETDIRECT_FW_OFF = 1,        // Windows Firewall is off on every network this PC is on
    NETDIRECT_FW_ALLOWED = 2,    // a rule (or an allowing default) lets UDP from strangers in
    NETDIRECT_FW_BLOCKED = 3,    // a block rule covers this game (ruleName)
    NETDIRECT_FW_NORULE = 4,     // no rule lets this game in: the default drops unsolicited UDP
    NETDIRECT_FW_BLOCKALL = 5,   // "Block all incoming connections" is set: no rule helps
};

enum {
    NETDIRECT_FWFIX_NONE = 0,     // no `firewall` fix ran
    NETDIRECT_FWFIX_DONE = 1,     // netsh ran elevated and returned 0
    NETDIRECT_FWFIX_DENIED = 2,   // the UAC prompt was refused
    NETDIRECT_FWFIX_FAILED = 3,   // could not start it, or netsh failed (fixCode)
};

typedef struct NetDirectFirewallResult {
    int generation;          // counts finished checks; 0 = none yet
    int state;               // NETDIRECT_FW_*
    char ruleName[96];       // BLOCKED: the block rule; ALLOWED: the allow rule ("" = the default allows)
    char thirdParty[128];    // firewalls of other products Windows Security Center reports on, "; "-separated
    int fix;                 // the last fix: NETDIRECT_FWFIX_*
    int remove;              // that fix was `firewall remove`
    unsigned int fixCode;    // FAILED: netsh's exit code, or the Win32 error
    char error[96];          // UNKNOWN: why
} NetDirectFirewallResult;

// Reads the firewall settings on a worker thread for UDP port `port` (host
// order). Returns 1 when started, 0 when a check or fix is already running.
int NetDirectFw_StartCheck(int port);

// Asks Windows (UAC) to run netsh elevated: remove == 0 deletes every inbound
// rule for this exe and adds an allow rule for its UDP; remove != 0 deletes
// that allow rule. Then checks again. Call it on the game thread: the window in
// front (the game's) owns the UAC prompt. Returns 1 when started, 0 when busy.
int NetDirectFw_StartFix(int remove, int port);

int NetDirectFw_Busy(void);
void NetDirectFw_GetResult(NetDirectFirewallResult *out);

#ifdef __cplusplus
}
#endif

#endif
