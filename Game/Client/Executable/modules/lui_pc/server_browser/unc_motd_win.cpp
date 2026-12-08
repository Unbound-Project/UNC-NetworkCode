#if defined(_WIN32) && !defined(T6_NX) && !defined(__ANDROID__)
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "advapi32.lib")
namespace unc_motd {
static volatile LONG state; // 0 idle, 1 fetching, 2 complete
static char payload[600], *headline, *message;
static DWORD lastRequest;
static DWORD WINAPI fetch(void*) {
    HINTERNET session = WinHttpOpen(L"UNC MOTD/1", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, NULL, NULL, 0);
    HINTERNET connection = NULL, request = NULL;
    DWORD used = 0, status = 0, size = sizeof(status);
    bool complete = false;
    if (session) {
        WinHttpSetTimeouts(session, 3000, 3000, 3000, 3000);
        connection = WinHttpConnect(session, L"connect.unc-bo2.fun", INTERNET_DEFAULT_HTTPS_PORT, 0);
    }
    if (connection) request = WinHttpOpenRequest(connection,L"GET",L"/api/mod/motd/current",
        NULL,WINHTTP_NO_REFERER,WINHTTP_DEFAULT_ACCEPT_TYPES,WINHTTP_FLAG_SECURE);
    DWORD redirects = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
    if (request && WinHttpSetOption(request,WINHTTP_OPTION_REDIRECT_POLICY,&redirects,sizeof(redirects))
        && WinHttpSendRequest(request,NULL,0,NULL,0,0,0) && WinHttpReceiveResponse(request,NULL)
        && WinHttpQueryHeaders(request,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,NULL,&status,&size,NULL)
        && status==200) {
        while (used<sizeof(payload)-1) {
            DWORD n = 0;
            if (!WinHttpReadData(request,payload+used,sizeof(payload)-1-used,&n)) break;
            if (!n) { complete=true; break; }
            used+=n;
        }
    }
    if (request) WinHttpCloseHandle(request);
    if (connection) WinHttpCloseHandle(connection);
    if (session) WinHttpCloseHandle(session);
    payload[used]=0;
    headline=message=NULL;
    if (complete && strlen(payload)==used) {
        char *first=strchr(payload,'\n'), *second=first?strchr(first+1,'\n'):NULL;
        if (first && first!=payload && first-payload<=16 && second && second>first+1 && second-first<=65
            && second[1] && strlen(second+1)<=480) {
            *first=*second=0;
            if (payload[0]!='0' && strspn(payload,"0123456789")==strlen(payload)) {
                bool valid=true;
                for (char *p=first+1;p<payload+used;++p) {
                    if (p==second || (p>second && *p=='\n')) continue;
                    if (*p<32 || *p>126 || *p=='^') { valid=false; break; }
                }
                if (valid) {headline=first+1; message=second+1;}
            }
        }
    }
    InterlockedExchange(&state,2);
    return 0;
}
int query(const char *op, const char *id, unsigned long long xuid, const char **out) {
    if (!op) return 0;
    LONG current=InterlockedCompareExchange(&state,0,0);
    if (!strcmp(op,"start") && current!=1 && (!lastRequest || GetTickCount()-lastRequest>=60000)) {
        lastRequest=GetTickCount();
        InterlockedExchange(&state,1);
        HANDLE thread=CreateThread(NULL,0,fetch,NULL,0,NULL);
        if (thread) CloseHandle(thread);
        else {headline=NULL;InterlockedExchange(&state,2);}
        return 0;
    }
    if (current==1) {out[0]="pending";return 1;}
    if (current!=2 || !headline) return 0;
    char key[40], seen[24]={};
    _snprintf_s(key,sizeof(key),_TRUNCATE,"profile-%016llx",xuid);
    const char *subkey="Software\\UNC\\MOTD";
    if (!strcmp(op,"seen")) {
        if (id && !strcmp(id,payload)) RegSetKeyValueA(HKEY_CURRENT_USER,subkey,key,REG_SZ,id,(DWORD)strlen(id)+1);
        return 0;
    }
    DWORD size=sizeof(seen);
    if (RegGetValueA(HKEY_CURRENT_USER,subkey,key,RRF_RT_REG_SZ,NULL,seen,&size)==ERROR_SUCCESS && !strcmp(seen,payload)) return 0;
    out[0]=payload;out[1]=headline;out[2]=message;
    return 3;
}
}

#endif
