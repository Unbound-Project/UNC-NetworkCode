// ============================================================================
// NOT RETAIL: the PC's own firewall in front of the direct transport (network
// roadmap part A, REDE_ROADMAP.md).
//
// UPnP opens the router, not the PC. Windows Firewall drops unsolicited
// inbound UDP for a program that has no allow rule, and cancelling its "Allow
// access?" prompt the first time a program listens even adds a block rule for
// it. Then only players this game sent to first get in: a friend's `connect`
// says "did not answer" until the host has contacted them.
//
//   * Check (no admin): INetFwPolicy2 for the profiles this PC is on now,
//     whether the firewall is on in them, "block all incoming", and the
//     enabled inbound rules that cover this exe's UDP port. Windows Security
//     Center (WMI ROOT\SecurityCenter2, FirewallProduct) names the firewalls
//     of other products, which the game can only point at.
//   * Fix (only on `firewall`): one UAC prompt for cmd /c netsh: delete every
//     inbound rule for this exe, add an allow rule for its UDP on all profiles.
//
// Both run on a worker thread with their own COM apartment, so the game
// thread's COM state is never touched.
// ============================================================================
#define _CRT_SECURE_NO_WARNINGS   // every _snprintf here leaves room for the terminator
#include "net_direct_firewall.h"

#if BO2_NOT_RETAIL && defined(T6_NX) // NOT RETAIL: no Windows Firewall on this platform
// Android (and the Switch) have no Windows Firewall, COM or netsh. A check finishes at once with
// the state left UNKNOWN and the reason in `error`, so the invite and host flows do not wait on it;
// the fix never runs. Nothing here claims the port is open: the router (UPnP / STUN) still decides.
#include <string.h>
static NetDirectFirewallResult fw_nx_result;

extern "C" int NetDirectFw_StartCheck(int port)
{
    (void)port;
    fw_nx_result.generation += 1;
    fw_nx_result.state = NETDIRECT_FW_UNKNOWN;
    strncpy(fw_nx_result.error, "not applicable here: no Windows Firewall on this platform", sizeof(fw_nx_result.error) - 1);
    return 1;
}

extern "C" int NetDirectFw_StartFix(int remove, int port)
{
    (void)port;
    fw_nx_result.fix = NETDIRECT_FWFIX_FAILED;
    fw_nx_result.remove = remove;
    fw_nx_result.fixCode = 0;
    return NetDirectFw_StartCheck(port);
}

extern "C" int NetDirectFw_Busy(void)
{
    return 0;
}

extern "C" void NetDirectFw_GetResult(NetDirectFirewallResult *out)
{
    *out = fw_nx_result;
}

#elif BO2_NOT_RETAIL // NOT RETAIL: Windows Firewall check for the direct transport
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <shellapi.h>
#include <netfw.h>
#include <wbemcli.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <stdlib.h>

#define FW_RULE_NAME L"T6-Rebuild (UDP in)"

static volatile LONG fw_lock;
static volatile LONG fw_busy;
static NetDirectFirewallResult fw_result;   // guarded by fw_lock

static void Fw_Lock(void)
{
    while (InterlockedCompareExchange(&fw_lock, 1, 0) != 0) {
        Sleep(0);
    }
}

static void Fw_Unlock(void)
{
    InterlockedExchange(&fw_lock, 0);
}

static void Fw_Narrow(const wchar_t *text, char *out, int size)
{
    if (text == (const wchar_t *)0 ||
        WideCharToMultiByte(CP_ACP, 0, text, -1, out, size, "?", (BOOL *)0) == 0) {
        out[0] = '\0';
    }
    out[size - 1] = '\0';
}

static bool Fw_SamePath(BSTR rulePath, const wchar_t *exe)
{
    wchar_t expanded[MAX_PATH * 2];
    DWORD n;

    n = ExpandEnvironmentStringsW(rulePath, expanded, (DWORD)(sizeof(expanded) / sizeof(expanded[0])));
    if (n == 0 || n > sizeof(expanded) / sizeof(expanded[0])) {
        return _wcsicmp(rulePath, exe) == 0;
    }
    return _wcsicmp(expanded, exe) == 0;
}

static bool Fw_IsAny(BSTR text)
{
    return text == (BSTR)0 || text[0] == L'\0' || wcscmp(text, L"*") == 0;
}

// LocalPorts: "*", or "4976", "4976-4980,27015"; keywords (RPC, Teredo...) cover nothing here.
static bool Fw_PortsCover(BSTR ports, int port)
{
    const wchar_t *p;
    wchar_t *end;
    long low;
    long high;

    if (Fw_IsAny(ports)) {
        return true;
    }
    for (p = ports; *p != L'\0';) {
        low = wcstol(p, &end, 10);
        if (end != p) {
            high = low;
            p = end;
            if (*p == L'-') {
                high = wcstol(p + 1, &end, 10);
                p = end;
            }
            if (port >= low && port <= high) {
                return true;
            }
        }
        while (*p != L'\0' && *p != L',') {
            ++p;
        }
        if (*p == L',') {
            ++p;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// The check
// ---------------------------------------------------------------------------
typedef struct {
    long enabledProfiles;   // active profiles with the firewall on
    long allowedProfiles;   // of those, the ones an allow rule covers
    bool blocked;
    char blockName[96];
    char allowName[96];
} FwRuleScan;

static void Fw_ScanRule(INetFwRule *rule, const wchar_t *exe, int port, FwRuleScan *scan)
{
    VARIANT_BOOL enabled = VARIANT_FALSE;
    NET_FW_RULE_DIRECTION direction = NET_FW_RULE_DIR_OUT;
    NET_FW_ACTION action = NET_FW_ACTION_ALLOW;
    long profiles = 0;
    long protocol = 0;
    BSTR app = (BSTR)0;
    BSTR service = (BSTR)0;
    BSTR ports = (BSTR)0;
    BSTR remote = (BSTR)0;
    BSTR name = (BSTR)0;
    BSTR package = (BSTR)0;
    INetFwRule3 *rule3 = (INetFwRule3 *)0;

    if (FAILED(rule->get_Enabled(&enabled)) || enabled == VARIANT_FALSE ||
        FAILED(rule->get_Direction(&direction)) || direction != NET_FW_RULE_DIR_IN ||
        FAILED(rule->get_Profiles(&profiles)) || (profiles & scan->enabledProfiles) == 0 ||
        FAILED(rule->get_Protocol(&protocol)) || (protocol != 17 && protocol != NET_FW_IP_PROTOCOL_ANY)) {
        return;
    }
    rule->get_ApplicationName(&app);
    rule->get_ServiceName(&service);
    rule->get_LocalPorts(&ports);
    rule->get_RemoteAddresses(&remote);
    // A Store app's rule ("Microsoft Store ... ServerCapability", 2026-10-15)
    // has no program path, no package id and any port: an owner (a user SID)
    // makes it an app container rule, which does not apply to a desktop exe.
    if (SUCCEEDED(rule->QueryInterface(__uuidof(INetFwRule3), (void **)&rule3))) {
        rule3->get_LocalAppPackageId(&package);
        if (package == (BSTR)0 || package[0] == L'\0') {
            SysFreeString(package);
            package = (BSTR)0;
            rule3->get_LocalUserOwner(&package);
        }
        rule3->Release();
    }
    // A rule for another program, a service or a Store app does not cover this
    // game; one limited to some remote addresses (LocalSubnet...) does not
    // decide for strangers on the internet either way.
    if ((app == (BSTR)0 || app[0] == L'\0' || Fw_SamePath(app, exe)) && Fw_IsAny(service) && Fw_IsAny(remote) &&
        (package == (BSTR)0 || package[0] == L'\0') &&
        Fw_PortsCover(ports, port) && SUCCEEDED(rule->get_Action(&action))) {
        rule->get_Name(&name);
        if (action == NET_FW_ACTION_BLOCK) {
            if (!scan->blocked) {
                Fw_Narrow(name, scan->blockName, (int)sizeof(scan->blockName));
            }
            scan->blocked = true;
        } else if (action == NET_FW_ACTION_ALLOW) {
            if (scan->allowName[0] == '\0') {
                Fw_Narrow(name, scan->allowName, (int)sizeof(scan->allowName));
            }
            scan->allowedProfiles |= profiles & scan->enabledProfiles;
        }
    }
    SysFreeString(app);
    SysFreeString(service);
    SysFreeString(ports);
    SysFreeString(remote);
    SysFreeString(name);
    SysFreeString(package);
}

static void Fw_CheckWindows(int port, NetDirectFirewallResult *r)
{
    static const long kProfiles[3] = {NET_FW_PROFILE2_DOMAIN, NET_FW_PROFILE2_PRIVATE, NET_FW_PROFILE2_PUBLIC};
    INetFwPolicy2 *policy = (INetFwPolicy2 *)0;
    INetFwRules *rules = (INetFwRules *)0;
    IUnknown *enumUnknown = (IUnknown *)0;
    IEnumVARIANT *items = (IEnumVARIANT *)0;
    INetFwRule *rule;
    VARIANT item;
    ULONG fetched;
    VARIANT_BOOL on;
    NET_FW_ACTION defaultAction;
    FwRuleScan scan;
    wchar_t exe[MAX_PATH];
    long current = 0;
    long defaultAllows = 0;
    bool blockAll = false;
    HRESULT hr;
    int i;

    memset(&scan, 0, sizeof(scan));
    if (GetModuleFileNameW((HMODULE)0, exe, MAX_PATH) == 0) {
        _snprintf(r->error, sizeof(r->error) - 1, "GetModuleFileName failed (%lu)", GetLastError());
        return;
    }
    hr = CoCreateInstance(__uuidof(NetFwPolicy2), (IUnknown *)0, CLSCTX_INPROC_SERVER, __uuidof(INetFwPolicy2),
                          (void **)&policy);
    if (FAILED(hr)) {
        _snprintf(r->error, sizeof(r->error) - 1, "the firewall API is not available (0x%08lx)", (unsigned long)hr);
        return;
    }
    if (FAILED(policy->get_CurrentProfileTypes(&current))) {
        current = NET_FW_PROFILE2_PUBLIC;
    }
    for (i = 0; i < 3; ++i) {
        if ((current & kProfiles[i]) == 0 ||
            FAILED(policy->get_FirewallEnabled((NET_FW_PROFILE_TYPE2)kProfiles[i], &on)) || on == VARIANT_FALSE) {
            continue;
        }
        scan.enabledProfiles |= kProfiles[i];
        if (SUCCEEDED(policy->get_BlockAllInboundTraffic((NET_FW_PROFILE_TYPE2)kProfiles[i], &on)) && on != VARIANT_FALSE) {
            blockAll = true;
        }
        if (SUCCEEDED(policy->get_DefaultInboundAction((NET_FW_PROFILE_TYPE2)kProfiles[i], &defaultAction)) &&
            defaultAction == NET_FW_ACTION_ALLOW) {
            defaultAllows |= kProfiles[i];
        }
    }
    if (scan.enabledProfiles == 0) {
        r->state = NETDIRECT_FW_OFF;
    } else if (blockAll) {
        r->state = NETDIRECT_FW_BLOCKALL;
    } else if (FAILED(policy->get_Rules(&rules)) || FAILED(rules->get__NewEnum(&enumUnknown)) ||
               FAILED(enumUnknown->QueryInterface(__uuidof(IEnumVARIANT), (void **)&items))) {
        _snprintf(r->error, sizeof(r->error) - 1, "the firewall rules could not be read");
    } else {
        VariantInit(&item);
        while (items->Next(1, &item, &fetched) == S_OK && fetched == 1) {
            rule = (INetFwRule *)0;
            if (item.vt == VT_DISPATCH && item.pdispVal != (IDispatch *)0 &&
                SUCCEEDED(item.pdispVal->QueryInterface(__uuidof(INetFwRule), (void **)&rule))) {
                Fw_ScanRule(rule, exe, port, &scan);
                rule->Release();
            }
            VariantClear(&item);
        }
        // Block rules win over allow rules (Windows Firewall's order).
        if (scan.blocked) {
            r->state = NETDIRECT_FW_BLOCKED;
            memcpy(r->ruleName, scan.blockName, sizeof(r->ruleName));
        } else if (((scan.allowedProfiles | defaultAllows) & scan.enabledProfiles) == scan.enabledProfiles) {
            r->state = NETDIRECT_FW_ALLOWED;
            memcpy(r->ruleName, scan.allowName, sizeof(r->ruleName));
        } else {
            r->state = NETDIRECT_FW_NORULE;
        }
    }
    if (items != (IEnumVARIANT *)0) {
        items->Release();
    }
    if (enumUnknown != (IUnknown *)0) {
        enumUnknown->Release();
    }
    if (rules != (INetFwRules *)0) {
        rules->Release();
    }
    policy->Release();
}

// Firewalls of other products (Norton, Kaspersky...) that are on. Security
// Center is a client Windows feature: on a server the namespace is missing.
static void Fw_CheckThirdParty(NetDirectFirewallResult *r)
{
    IWbemLocator *locator = (IWbemLocator *)0;
    IWbemServices *services = (IWbemServices *)0;
    IEnumWbemClassObject *found = (IEnumWbemClassObject *)0;
    IWbemClassObject *product;
    BSTR space;
    BSTR language;
    BSTR query;
    VARIANT name;
    VARIANT state;
    ULONG returned;
    char text[64];
    size_t used;

    if (FAILED(CoCreateInstance(__uuidof(WbemLocator), (IUnknown *)0, CLSCTX_INPROC_SERVER, __uuidof(IWbemLocator),
                                (void **)&locator))) {
        return;
    }
    space = SysAllocString(L"ROOT\\SecurityCenter2");
    language = SysAllocString(L"WQL");
    query = SysAllocString(L"SELECT displayName, productState FROM FirewallProduct");
    if (SUCCEEDED(locator->ConnectServer(space, (BSTR)0, (BSTR)0, (BSTR)0, 0, (BSTR)0, (IWbemContext *)0, &services))) {
        CoSetProxyBlanket(services, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, (OLECHAR *)0, RPC_C_AUTHN_LEVEL_CALL,
                          RPC_C_IMP_LEVEL_IMPERSONATE, (RPC_AUTH_IDENTITY_HANDLE)0, EOAC_NONE);
        if (SUCCEEDED(services->ExecQuery(language, query, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY,
                                          (IWbemContext *)0, &found))) {
            while (found->Next(3000, 1, &product, &returned) == WBEM_S_NO_ERROR && returned == 1) {
                VariantInit(&name);
                VariantInit(&state);
                // productState bits 12..15: 1 = on (the usual decoding of the
                // undocumented field, e.g. 0x061000 on, 0x060000 off).
                if (SUCCEEDED(product->Get(L"displayName", 0, &name, (CIMTYPE *)0, (long *)0)) && name.vt == VT_BSTR &&
                    SUCCEEDED(product->Get(L"productState", 0, &state, (CIMTYPE *)0, (long *)0)) &&
                    (state.vt == VT_I4 || state.vt == VT_UI4) && ((state.ulVal >> 12) & 0xf) == 1) {
                    Fw_Narrow(name.bstrVal, text, (int)sizeof(text));
                    used = strlen(r->thirdParty);
                    // Security Center can list a product twice (seen with Kaspersky).
                    if (text[0] != '\0' && strstr(r->thirdParty, text) == (char *)0 &&
                        used + strlen(text) + 3 < sizeof(r->thirdParty)) {
                        _snprintf(r->thirdParty + used, sizeof(r->thirdParty) - used - 1, "%s%s", used != 0 ? "; " : "",
                                  text);
                    }
                }
                VariantClear(&name);
                VariantClear(&state);
                product->Release();
            }
            found->Release();
        }
        services->Release();
    }
    SysFreeString(space);
    SysFreeString(language);
    SysFreeString(query);
    locator->Release();
}

static void Fw_Check(int port, NetDirectFirewallResult *r)
{
    HRESULT init = CoInitializeEx((void *)0, COINIT_MULTITHREADED);

    r->state = NETDIRECT_FW_UNKNOWN;
    r->ruleName[0] = '\0';
    r->thirdParty[0] = '\0';
    r->error[0] = '\0';
    if (FAILED(init)) {
        _snprintf(r->error, sizeof(r->error) - 1, "COM did not start (0x%08lx)", (unsigned long)init);
        return;
    }
    Fw_CheckWindows(port, r);
    Fw_CheckThirdParty(r);
    CoUninitialize();
}

// ---------------------------------------------------------------------------
// The fix
// ---------------------------------------------------------------------------
static void Fw_Fix(int remove, HWND window, NetDirectFirewallResult *r)
{
    SHELLEXECUTEINFOW run;
    wchar_t exe[MAX_PATH];
    wchar_t cmd[MAX_PATH + 16];
    wchar_t args[3 * MAX_PATH + 256];
    DWORD code = 0;
    UINT length;
    HRESULT init;

    r->remove = remove;
    r->fixCode = 0;
    length = GetSystemDirectoryW(cmd, MAX_PATH);
    if (GetModuleFileNameW((HMODULE)0, exe, MAX_PATH) == 0 || length == 0 || length >= MAX_PATH) {
        r->fix = NETDIRECT_FWFIX_FAILED;
        r->fixCode = GetLastError();
        return;
    }
    wcscat(cmd, L"\\cmd.exe");
    if (remove) {
        _snwprintf(args, sizeof(args) / sizeof(args[0]) - 1,
                   L"/c netsh advfirewall firewall delete rule name=\"" FW_RULE_NAME L"\" >nul");
    } else {
        // `name=all program=` takes every inbound rule for this exe, the block
        // rule a cancelled "Allow access?" prompt adds among them (its name is
        // the exe's description, not something to match on).
        _snwprintf(args, sizeof(args) / sizeof(args[0]) - 1,
                   L"/c netsh advfirewall firewall delete rule name=all dir=in program=\"%s\" >nul & "
                   L"netsh advfirewall firewall add rule name=\"" FW_RULE_NAME L"\" dir=in action=allow "
                   L"program=\"%s\" protocol=UDP profile=any enable=yes >nul",
                   exe, exe);
    }
    args[sizeof(args) / sizeof(args[0]) - 1] = L'\0';
    // ShellExecuteEx wants COM, in a single-threaded apartment.
    init = CoInitializeEx((void *)0, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    memset(&run, 0, sizeof(run));
    run.cbSize = sizeof(run);
    run.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    run.hwnd = window;
    run.lpVerb = L"runas";
    run.lpFile = cmd;
    run.lpParameters = args;
    run.nShow = SW_HIDE;
    if (!ShellExecuteExW(&run)) {
        code = GetLastError();
        r->fix = code == ERROR_CANCELLED ? NETDIRECT_FWFIX_DENIED : NETDIRECT_FWFIX_FAILED;
        r->fixCode = code;
    } else if (run.hProcess == (HANDLE)0) {
        r->fix = NETDIRECT_FWFIX_FAILED;
    } else {
        if (WaitForSingleObject(run.hProcess, 30000) != WAIT_OBJECT_0 || !GetExitCodeProcess(run.hProcess, &code)) {
            code = WAIT_TIMEOUT;
        }
        CloseHandle(run.hProcess);
        r->fix = code == 0 ? NETDIRECT_FWFIX_DONE : NETDIRECT_FWFIX_FAILED;
        r->fixCode = code;
    }
    if (SUCCEEDED(init)) {
        CoUninitialize();
    }
}

// ---------------------------------------------------------------------------
// The worker
// ---------------------------------------------------------------------------
typedef struct {
    int port;
    int fix;      // 0 = check only, 1 = fix, 2 = remove
    HWND window;
} FwJob;

static DWORD WINAPI Fw_Worker(LPVOID param)
{
    FwJob job = *(FwJob *)param;
    NetDirectFirewallResult r;

    free(param);
    Fw_Lock();
    r = fw_result;
    Fw_Unlock();
    if (job.fix != 0) {
        Fw_Fix(job.fix == 2, job.window, &r);
    } else {
        r.fix = NETDIRECT_FWFIX_NONE;
    }
    Fw_Check(job.port, &r);
    Fw_Lock();
    r.generation = fw_result.generation + 1;
    fw_result = r;
    Fw_Unlock();
    InterlockedExchange(&fw_busy, 0);
    return 0;
}

static int Fw_Start(int port, int fix, HWND window)
{
    FwJob *job;
    HANDLE thread;

    if (InterlockedCompareExchange(&fw_busy, 1, 0) != 0) {
        return 0;
    }
    job = (FwJob *)malloc(sizeof(FwJob));
    if (job != (FwJob *)0) {
        job->port = port;
        job->fix = fix;
        job->window = window;
        thread = CreateThread((LPSECURITY_ATTRIBUTES)0, 0, Fw_Worker, job, 0, (LPDWORD)0);
        if (thread != (HANDLE)0) {
            CloseHandle(thread);
            return 1;
        }
        free(job);
    }
    InterlockedExchange(&fw_busy, 0);
    return 0;
}

extern "C" int NetDirectFw_StartCheck(int port)
{
    return Fw_Start(port, 0, (HWND)0);
}

extern "C" int NetDirectFw_StartFix(int remove, int port)
{
    // Without an owner in front, the UAC prompt can open behind the game and
    // only flash on the taskbar.
    return Fw_Start(port, remove ? 2 : 1, GetForegroundWindow());
}

extern "C" int NetDirectFw_Busy(void)
{
    return fw_busy != 0;
}

extern "C" void NetDirectFw_GetResult(NetDirectFirewallResult *out)
{
    Fw_Lock();
    *out = fw_result;
    Fw_Unlock();
}

#endif
