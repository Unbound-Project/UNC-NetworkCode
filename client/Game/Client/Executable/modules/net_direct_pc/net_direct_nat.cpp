// ============================================================================
// NOT RETAIL: playing over the internet without a VPN (network plan phase 4).
//
// Retail reached players behind home routers through Demonware (its relay and
// NAT probing, bdNATTravClient). The direct transport needs its own way in:
//
//   * STUN (RFC 5389): a Binding Request sent from the GAME socket to a public
//     STUN server comes back with the address and port the router gave that
//     socket. Two servers are asked; when they report different mappings the
//     router allocates per destination ("symmetric" NAT) and hole punching
//     cannot work. The answers arrive through the game's recv hook, which hands
//     them here (NetDirectNat_TakePacket) instead of to the engine.
//   * UPnP IGD: when hosting, ask the router to forward the game port
//     (SSDP M-SEARCH on every interface, the device description, then the
//     WANIPConnection / WANPPPConnection SOAP calls GetExternalIPAddress and
//     AddPortMapping, UDP, renewed while the game runs).
//   * Hole punching: datagrams to a peer's public address open this side's NAT
//     for that peer; with both sides doing it (the client's `connect` packets
//     are its half) a cone NAT lets the game through without a forwarded port.
//
// Everything slow runs on worker threads; the game only reads the result.
// Compiled against the real <winsock2.h>, so no prelude (see net_direct_nat.h).
// ============================================================================
#include "net_direct_nat.h"
#include "net_direct_socket.h"

#if BO2_NOT_RETAIL // NOT RETAIL: NAT traversal for the direct transport
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

// ---------------------------------------------------------------------------
// Shared state
// ---------------------------------------------------------------------------
static volatile LONG nat_lock;
static volatile LONG nat_busy;
static NetDirectNatResult nat_result;   // guarded by nat_lock

static void Nat_Lock(void)
{
    while (InterlockedCompareExchange(&nat_lock, 1, 0) != 0) {
        Sleep(0);
    }
}

static void Nat_Unlock(void)
{
    InterlockedExchange(&nat_lock, 0);
}

static unsigned int Nat_Random(void)
{
    LARGE_INTEGER counter;
    static volatile LONG seed;

    QueryPerformanceCounter(&counter);
    return (unsigned int)counter.LowPart * 2654435761u ^ (unsigned int)InterlockedIncrement(&seed) * 40503u ^
           GetTickCount();
}

static bool Nat_IsPrivate(unsigned int ip)   // network order
{
    const unsigned char *b = (const unsigned char *)&ip;

    return b[0] == 10 || (b[0] == 172 && (b[1] & 0xf0) == 16) || (b[0] == 192 && b[1] == 168) ||
           (b[0] == 100 && (b[1] & 0xc0) == 64) || b[0] == 127 || (b[0] == 169 && b[1] == 254) || b[0] == 0;
}

// ---------------------------------------------------------------------------
// STUN
// ---------------------------------------------------------------------------
#define NAT_STUN_COOKIE 0x2112a442u
#define NAT_STUN_SERVERS 3

static const struct {
    const char *host;
    unsigned short port;
} nat_stunServers[NAT_STUN_SERVERS] = {
    {"stun.l.google.com", 19302},
    {"stun1.l.google.com", 19302},
    {"stun.cloudflare.com", 3478},
};

static struct {
    unsigned int ip;          // network order, 0 = unresolved
    unsigned short port;      // network order
    unsigned char txn[12];
    volatile LONG answered;
    unsigned int mappedIp;    // network order
    unsigned short mappedPort;   // host order
} nat_stun[NAT_STUN_SERVERS];

static int Nat_StunTake(unsigned int ip, unsigned short port, const unsigned char *data, int len)
{
    int i;
    int msgLen;
    int off;
    int type;
    int attrLen;
    unsigned int mappedIp = 0;
    unsigned short mappedPort = 0;
    bool found = false;

    if (len < 20 || data[0] != 0x01 || data[1] != 0x01 || data[4] != 0x21 || data[5] != 0x12 || data[6] != 0xa4 ||
        data[7] != 0x42) {
        return 0;
    }
    for (i = 0; i < NAT_STUN_SERVERS; ++i) {
        if (nat_stun[i].ip == ip && nat_stun[i].port == port && memcmp(nat_stun[i].txn, data + 8, 12) == 0) {
            break;
        }
    }
    if (i == NAT_STUN_SERVERS) {
        for (i = 0; i < NAT_STUN_SERVERS; ++i) {
            if (nat_stun[i].ip == ip && nat_stun[i].port == port) {
                return 1;   // a STUN server we asked, an older run's answer: not for the engine either
            }
        }
        return 0;   // not from a STUN server we asked: the engine's filter decides
    }
    msgLen = (data[2] << 8) | data[3];
    if (20 + msgLen < len) {
        len = 20 + msgLen;
    }
    for (off = 20; off + 4 <= len; off += 4 + ((attrLen + 3) & ~3)) {
        type = (data[off] << 8) | data[off + 1];
        attrLen = (data[off + 2] << 8) | data[off + 3];
        if (off + 4 + attrLen > len || attrLen < 8 || data[off + 5] != 0x01) {   // family 1 = IPv4
            continue;
        }
        if (type == 0x0020) {   // XOR-MAPPED-ADDRESS
            mappedPort = (unsigned short)((((data[off + 6] << 8) | data[off + 7])) ^ (NAT_STUN_COOKIE >> 16));
            ((unsigned char *)&mappedIp)[0] = (unsigned char)(data[off + 8] ^ 0x21);
            ((unsigned char *)&mappedIp)[1] = (unsigned char)(data[off + 9] ^ 0x12);
            ((unsigned char *)&mappedIp)[2] = (unsigned char)(data[off + 10] ^ 0xa4);
            ((unsigned char *)&mappedIp)[3] = (unsigned char)(data[off + 11] ^ 0x42);
            found = true;
            break;
        }
        if (type == 0x0001 && !found) {   // MAPPED-ADDRESS (older servers)
            mappedPort = (unsigned short)((data[off + 6] << 8) | data[off + 7]);
            memcpy(&mappedIp, data + off + 8, 4);
            found = true;
        }
    }
    if (found && nat_stun[i].answered == 0) {
        nat_stun[i].mappedIp = mappedIp;
        nat_stun[i].mappedPort = mappedPort;
        InterlockedExchange(&nat_stun[i].answered, 1);
    }
    return 1;
}

// A retransmission keeps the transaction ID (RFC 5389 7.2.1): an answer to the
// first send may still be waiting unread when the game was busy (a loading
// screen does not read packets), and it must still match.
static void Nat_StunSend(int i)
{
    unsigned char request[20];

    request[0] = 0x00;   // Binding Request
    request[1] = 0x01;
    request[2] = 0x00;   // no attributes
    request[3] = 0x00;
    request[4] = 0x21;
    request[5] = 0x12;
    request[6] = 0xa4;
    request[7] = 0x42;
    memcpy(request + 8, nat_stun[i].txn, 12);
    NetDirectSock_Send(nat_stun[i].ip, nat_stun[i].port, request, (int)sizeof(request));
}

static void Nat_RunStun(NetDirectNatResult *r)
{
    int i;
    int round;
    int waited;
    int answers;
    int first = -1;
    int second = -1;
    unsigned int ip;
    unsigned int random;
    int j;

    for (i = 0; i < NAT_STUN_SERVERS; ++i) {
        InterlockedExchange(&nat_stun[i].answered, 0);
        for (j = 0; j < 12; j += 4) {   // before the address: Nat_StunTake matches on both
            random = Nat_Random();
            memcpy(nat_stun[i].txn + j, &random, 4);
        }
        if (NetDirectSock_Resolve(nat_stunServers[i].host, &ip)) {
            nat_stun[i].port = htons(nat_stunServers[i].port);
            nat_stun[i].ip = ip;
        } else {
            nat_stun[i].ip = 0;
        }
    }
    for (round = 0; round < 3; ++round) {
        for (i = 0; i < NAT_STUN_SERVERS; ++i) {
            if (nat_stun[i].ip != 0 && nat_stun[i].answered == 0) {
                Nat_StunSend(i);
            }
        }
        for (waited = 0; waited < 1000; waited += 50) {
            Sleep(50);
            answers = 0;
            for (i = 0; i < NAT_STUN_SERVERS; ++i) {
                answers += nat_stun[i].answered != 0;
            }
            if (answers >= 2) {
                break;
            }
        }
        if (answers >= 2) {
            break;
        }
    }
    for (i = 0; i < NAT_STUN_SERVERS; ++i) {
        if (nat_stun[i].answered != 0) {
            if (first < 0) {
                first = i;
            } else if (second < 0) {
                second = i;
            }
        }
    }
    r->stunAnswers = (first >= 0) + (second >= 0);
    if (first >= 0) {
        r->stunIp = nat_stun[first].mappedIp;
        r->stunPort = nat_stun[first].mappedPort;
    }
    r->stunSymmetric = second >= 0 && (nat_stun[second].mappedIp != nat_stun[first].mappedIp ||
                                       nat_stun[second].mappedPort != nat_stun[first].mappedPort);
}

// ---------------------------------------------------------------------------
// HTTP over TCP (UPnP description and SOAP), blocking with timeouts
// ---------------------------------------------------------------------------
#define NAT_HTTP_TIMEOUT_MS 3000
#define NAT_HTTP_MAX 65536

// "http://host[:port]/path" -> parts. Returns false when not http.
static bool Nat_ParseUrl(const char *url, char *host, int hostSize, unsigned short *port, char *path, int pathSize)
{
    const char *p;
    const char *hostEnd;
    int n;

    if (_strnicmp(url, "http://", 7) != 0) {
        return false;
    }
    p = url + 7;
    for (hostEnd = p; *hostEnd != '\0' && *hostEnd != ':' && *hostEnd != '/'; ++hostEnd) {
    }
    n = (int)(hostEnd - p);
    if (n <= 0 || n >= hostSize) {
        return false;
    }
    memcpy(host, p, n);
    host[n] = '\0';
    *port = 80;
    if (*hostEnd == ':') {
        *port = (unsigned short)atoi(hostEnd + 1);
        for (++hostEnd; *hostEnd >= '0' && *hostEnd <= '9'; ++hostEnd) {
        }
    }
    _snprintf(path, pathSize - 1, "%s", *hostEnd == '/' ? hostEnd : "/");
    path[pathSize - 1] = '\0';
    return *port != 0;
}

// Sends request, reads the whole answer (Connection: close). Returns its length
// or -1; *localIp is this PC's address on the way to host (network order).
static int Nat_Http(const char *host, unsigned short port, const char *request, int requestLen, char *answer,
                    int answerSize, unsigned int *localIp)
{
    SOCKET s;
    sockaddr_in addr;
    sockaddr_in local;
    int localLen = sizeof(local);
    unsigned int ip;
    u_long nonBlocking = 1;
    fd_set writeSet;
    fd_set errorSet;
    timeval timeout;
    DWORD recvTimeout = NAT_HTTP_TIMEOUT_MS;
    int total = 0;
    int got;
    int sent;

    if (!NetDirectSock_Resolve(host, &ip)) {
        return -1;
    }
    s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
        return -1;
    }
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = ip;
    addr.sin_port = htons(port);
    ioctlsocket(s, FIONBIO, &nonBlocking);
    connect(s, (const sockaddr *)&addr, sizeof(addr));
    FD_ZERO(&writeSet);
    FD_ZERO(&errorSet);
    FD_SET(s, &writeSet);
    FD_SET(s, &errorSet);
    timeout.tv_sec = NAT_HTTP_TIMEOUT_MS / 1000;
    timeout.tv_usec = 0;
    if (select(0, 0, &writeSet, &errorSet, &timeout) <= 0 || !FD_ISSET(s, &writeSet)) {
        closesocket(s);
        return -1;
    }
    nonBlocking = 0;
    ioctlsocket(s, FIONBIO, &nonBlocking);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&recvTimeout, sizeof(recvTimeout));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&recvTimeout, sizeof(recvTimeout));
    if (localIp != 0 && getsockname(s, (sockaddr *)&local, &localLen) == 0) {
        *localIp = local.sin_addr.s_addr;
    }
    while (total < requestLen) {
        sent = send(s, request + total, requestLen - total, 0);
        if (sent <= 0) {
            closesocket(s);
            return -1;
        }
        total += sent;
    }
    total = 0;
    while (total < answerSize - 1) {
        got = recv(s, answer + total, answerSize - 1 - total, 0);
        if (got <= 0) {
            break;
        }
        total += got;
    }
    answer[total] = '\0';
    closesocket(s);
    return total > 0 ? total : -1;
}

static int Nat_HttpStatus(const char *answer)
{
    const char *space = strchr(answer, ' ');

    return (_strnicmp(answer, "HTTP/", 5) == 0 && space != 0) ? atoi(space + 1) : 0;
}

// The text of the first <tag>...</tag> at or after from (namespace prefixes
// such as <m:NewExternalIPAddress> are matched by the local name).
static bool Nat_XmlValue(const char *from, const char *tag, char *out, int outSize, const char **after)
{
    const char *p = from;
    const char *nameStart;
    const char *close;
    int tagLen = (int)strlen(tag);
    int n;

    while ((p = strchr(p, '<')) != 0) {
        ++p;
        if (*p == '/' || *p == '?' || *p == '!') {
            continue;
        }
        nameStart = p;
        while (*p != '\0' && *p != '>' && *p != ' ' && *p != '/') {
            if (*p == ':') {
                nameStart = p + 1;
            }
            ++p;
        }
        if ((int)(p - nameStart) != tagLen || _strnicmp(nameStart, tag, tagLen) != 0) {
            continue;
        }
        p = strchr(p, '>');
        if (p == 0) {
            return false;
        }
        ++p;
        close = strchr(p, '<');
        if (close == 0) {
            return false;
        }
        n = (int)(close - p);
        if (n >= outSize) {
            n = outSize - 1;
        }
        memcpy(out, p, n);
        out[n] = '\0';
        if (after != 0) {
            *after = close;
        }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// UPnP IGD
// ---------------------------------------------------------------------------
static struct {
    bool found;
    char host[64];
    unsigned short port;
    char controlPath[256];
    char serviceType[96];
    unsigned int localIp;
} nat_igd;

// SSDP M-SEARCH on every interface; the LOCATION of the first gateway that answers.
static bool Nat_UpnpDiscover(char *location, int locationSize)
{
    static const char *const targets[] = {
        "urn:schemas-upnp-org:device:InternetGatewayDevice:1",
        "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
        "urn:schemas-upnp-org:service:WANIPConnection:1",
        "urn:schemas-upnp-org:service:WANPPPConnection:1",
    };
    unsigned int addrs[16];
    unsigned int broadcasts[16];
    int ifaceCount;
    SOCKET s;
    sockaddr_in to;
    sockaddr_in from;
    int fromLen;
    char packet[512];
    char answer[2048];
    int i;
    int t;
    int got;
    DWORD start;
    fd_set readSet;
    timeval timeout;
    const char *line;
    const char *end;
    int n;
    bool ok = false;

    s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) {
        return false;
    }
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(1900);
    inet_pton(AF_INET, "239.255.255.250", &to.sin_addr);
    ifaceCount = NetDirectSock_Interfaces(addrs, broadcasts, 16);
    for (i = -1; i < ifaceCount; ++i) {   // -1: the default interface
        if (i >= 0) {
            setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, (const char *)&addrs[i], sizeof(addrs[i]));
        }
        for (t = 0; t < (int)(sizeof(targets) / sizeof(targets[0])); ++t) {
            n = _snprintf(packet, sizeof(packet) - 1,
                          "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\n"
                          "ST: %s\r\n\r\n",
                          targets[t]);
            sendto(s, packet, n, 0, (const sockaddr *)&to, sizeof(to));
        }
    }
    start = GetTickCount();
    while (!ok && GetTickCount() - start < 2500) {
        FD_ZERO(&readSet);
        FD_SET(s, &readSet);
        timeout.tv_sec = 0;
        timeout.tv_usec = 250000;
        if (select(0, &readSet, 0, 0, &timeout) <= 0) {
            continue;
        }
        fromLen = sizeof(from);
        got = recvfrom(s, answer, sizeof(answer) - 1, 0, (sockaddr *)&from, &fromLen);
        if (got <= 0) {
            continue;
        }
        answer[got] = '\0';
        for (line = answer; line != 0 && *line != '\0'; line = strchr(line, '\n'), line = line != 0 ? line + 1 : 0) {
            if (_strnicmp(line, "LOCATION:", 9) != 0) {
                continue;
            }
            line += 9;
            while (*line == ' ' || *line == '\t') {
                ++line;
            }
            for (end = line; *end != '\0' && *end != '\r' && *end != '\n'; ++end) {
            }
            n = (int)(end - line);
            if (n > 0 && n < locationSize) {
                memcpy(location, line, n);
                location[n] = '\0';
                ok = true;
            }
            break;
        }
    }
    closesocket(s);
    return ok;
}

// The WAN connection service of the gateway described at location.
static bool Nat_UpnpFindService(const char *location)
{
    char *xml;
    char request[512];
    char path[256];
    char base[256];
    char serviceType[96];
    char controlUrl[256];
    char baseHost[64];
    unsigned short basePort;
    char basePath[256];
    const char *p;
    const char *after;
    int n;
    bool ok = false;

    if (!Nat_ParseUrl(location, nat_igd.host, (int)sizeof(nat_igd.host), &nat_igd.port, path, (int)sizeof(path))) {
        return false;
    }
    xml = (char *)malloc(NAT_HTTP_MAX);
    if (xml == 0) {
        return false;
    }
    n = _snprintf(request, sizeof(request) - 1, "GET %s HTTP/1.1\r\nHost: %s:%u\r\nConnection: close\r\n\r\n", path,
                  nat_igd.host, (unsigned int)nat_igd.port);
    if (Nat_Http(nat_igd.host, nat_igd.port, request, n, xml, NAT_HTTP_MAX, &nat_igd.localIp) > 0 &&
        Nat_HttpStatus(xml) == 200) {
        // WANIPConnection first; WANPPPConnection (DSL routers) otherwise.
        for (int pass = 0; pass < 2 && !ok; ++pass) {
            p = xml;
            while (Nat_XmlValue(p, "serviceType", serviceType, (int)sizeof(serviceType), &after)) {
                p = after;
                if (strstr(serviceType, pass == 0 ? ":WANIPConnection:" : ":WANPPPConnection:") == 0) {
                    continue;
                }
                if (!Nat_XmlValue(p, "controlURL", controlUrl, (int)sizeof(controlUrl), 0)) {
                    break;
                }
                _snprintf(nat_igd.serviceType, sizeof(nat_igd.serviceType) - 1, "%s", serviceType);
                if (Nat_ParseUrl(controlUrl, baseHost, (int)sizeof(baseHost), &basePort, basePath, (int)sizeof(basePath))) {
                    _snprintf(nat_igd.host, sizeof(nat_igd.host) - 1, "%s", baseHost);   // absolute control URL
                    nat_igd.port = basePort;
                    _snprintf(nat_igd.controlPath, sizeof(nat_igd.controlPath) - 1, "%s", basePath);
                } else if (Nat_XmlValue(xml, "URLBase", base, (int)sizeof(base), 0) &&
                           Nat_ParseUrl(base, baseHost, (int)sizeof(baseHost), &basePort, basePath, (int)sizeof(basePath))) {
                    _snprintf(nat_igd.host, sizeof(nat_igd.host) - 1, "%s", baseHost);
                    nat_igd.port = basePort;
                    _snprintf(nat_igd.controlPath, sizeof(nat_igd.controlPath) - 1, "%s%s", controlUrl[0] == '/' ? "" : "/",
                              controlUrl);
                } else {
                    _snprintf(nat_igd.controlPath, sizeof(nat_igd.controlPath) - 1, "%s%s", controlUrl[0] == '/' ? "" : "/",
                              controlUrl);
                }
                ok = true;
                break;
            }
        }
    }
    free(xml);
    nat_igd.found = ok;
    return ok;
}

// One SOAP action on the WAN connection service. Returns the HTTP status (0 on
// no answer); *errorCode is the UPnP errorCode of a 500 answer.
static int Nat_UpnpSoap(const char *action, const char *args, char *answer, int answerSize, int *errorCode)
{
    char body[1024];
    char *request;
    char code[16];
    int bodyLen;
    int requestLen;
    int status = 0;

    *errorCode = 0;
    bodyLen = _snprintf(body, sizeof(body) - 1,
                        "<?xml version=\"1.0\"?>\r\n"
                        "<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
                        "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
                        "<s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n",
                        action, nat_igd.serviceType, args, action);
    if (bodyLen <= 0) {
        return 0;
    }
    request = (char *)malloc(2048);
    if (request == 0) {
        return 0;
    }
    requestLen = _snprintf(request, 2047,
                           "POST %s HTTP/1.1\r\nHost: %s:%u\r\nContent-Type: text/xml; charset=\"utf-8\"\r\n"
                           "SOAPAction: \"%s#%s\"\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
                           nat_igd.controlPath, nat_igd.host, (unsigned int)nat_igd.port, nat_igd.serviceType, action,
                           bodyLen, body);
    if (requestLen > 0 && Nat_Http(nat_igd.host, nat_igd.port, request, requestLen, answer, answerSize, 0) > 0) {
        status = Nat_HttpStatus(answer);
        if (status != 200 && Nat_XmlValue(answer, "errorCode", code, (int)sizeof(code), 0)) {
            *errorCode = atoi(code);
        }
    }
    free(request);
    return status;
}

// AddPortMapping UDP externalPort -> this PC's localPort. Lease 2 h (renewed);
// routers that only take permanent leases (error 725) get lease 0.
static int Nat_UpnpMap(int externalPort, int localPort, int *errorCode)
{
    char args[640];
    char answer[2048];
    unsigned char *ip = (unsigned char *)&nat_igd.localIp;
    int lease;
    int status = 0;

    for (lease = 7200; lease >= 0; lease -= 7200) {
        _snprintf(args, sizeof(args) - 1,
                  "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>UDP</NewProtocol>"
                  "<NewInternalPort>%d</NewInternalPort><NewInternalClient>%u.%u.%u.%u</NewInternalClient>"
                  "<NewEnabled>1</NewEnabled><NewPortMappingDescription>T6 Zombies</NewPortMappingDescription>"
                  "<NewLeaseDuration>%d</NewLeaseDuration>",
                  externalPort, localPort, (unsigned int)ip[0], (unsigned int)ip[1], (unsigned int)ip[2],
                  (unsigned int)ip[3], lease);
        status = Nat_UpnpSoap("AddPortMapping", args, answer, (int)sizeof(answer), errorCode);
        if (status == 200 || *errorCode != 725) {
            break;
        }
    }
    return status;
}

// Reads the mapping back (GetSpecificPortMappingEntry): a router can answer
// AddPortMapping with 200 and keep an older mapping of the port to another PC.
// 1 = this PC and localPort, -1 = elsewhere (*mappedIp / *mappedPort), 0 = no answer.
static int Nat_UpnpCheck(int externalPort, int localPort, unsigned int *mappedIp, unsigned short *mappedPort)
{
    char args[256];
    char answer[2048];
    char text[32];
    unsigned int client = 0;
    int port = 0;
    int errorCode;

    _snprintf(args, sizeof(args) - 1,
              "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>UDP</NewProtocol>",
              externalPort);
    if (Nat_UpnpSoap("GetSpecificPortMappingEntry", args, answer, (int)sizeof(answer), &errorCode) != 200 ||
        !Nat_XmlValue(answer, "NewInternalClient", text, (int)sizeof(text), 0)) {
        return 0;
    }
    inet_pton(AF_INET, text, &client);
    if (Nat_XmlValue(answer, "NewInternalPort", text, (int)sizeof(text), 0)) {
        port = atoi(text);
    }
    *mappedIp = client;
    *mappedPort = (unsigned short)port;
    if (Nat_XmlValue(answer, "NewEnabled", text, (int)sizeof(text), 0) && text[0] == '0') {
        return -1;
    }
    return client == nat_igd.localIp && port == localPort ? 1 : -1;
}

static volatile LONG nat_renewing;
static int nat_mappedExternal;
static int nat_mappedLocal;

static DWORD WINAPI Nat_RenewThread(LPVOID)
{
    int errorCode;

    for (;;) {
        Sleep(50 * 60 * 1000);
        Nat_UpnpMap(nat_mappedExternal, nat_mappedLocal, &errorCode);
    }
}

static void Nat_RunUpnp(NetDirectNatResult *r, int localPort)
{
    char location[256];
    char answer[2048];
    char text[32];
    unsigned int extIp = 0;
    int errorCode = 0;
    int status = 0;
    int external;
    HANDLE thread;

    if (!nat_igd.found) {
        if (!Nat_UpnpDiscover(location, (int)sizeof(location))) {
            r->upnp = NETDIRECT_UPNP_NOROUTER;
            return;
        }
        if (!Nat_UpnpFindService(location)) {
            r->upnp = NETDIRECT_UPNP_FAILED;
            _snprintf(r->upnpDetail, sizeof(r->upnpDetail) - 1, "the router at %s has no WAN connection service", location);
            return;
        }
    }
    r->localIp = nat_igd.localIp;
    if (Nat_UpnpSoap("GetExternalIPAddress", "", answer, (int)sizeof(answer), &errorCode) == 200 &&
        Nat_XmlValue(answer, "NewExternalIPAddress", text, (int)sizeof(text), 0)) {
        inet_pton(AF_INET, text, &extIp);
    }
    // The game's port outside too when free; 718 = taken by another PC's mapping.
    for (external = localPort; external < localPort + NETDIRECT_PORT_TRIES; ++external) {
        status = Nat_UpnpMap(external, localPort, &errorCode);
        if (status == 200 || errorCode != 718) {
            break;
        }
    }
    if (status != 200) {
        r->upnp = NETDIRECT_UPNP_FAILED;
        if (status == 0) {
            _snprintf(r->upnpDetail, sizeof(r->upnpDetail) - 1, "the router did not answer AddPortMapping");
        } else {
            _snprintf(r->upnpDetail, sizeof(r->upnpDetail) - 1, "AddPortMapping refused (HTTP %d, UPnP error %d)", status,
                      errorCode);
        }
        return;
    }
    r->upnpExtIp = extIp;
    r->upnpExtPort = (unsigned short)external;
    r->upnp = (extIp != 0 && !Nat_IsPrivate(extIp)) ? NETDIRECT_UPNP_OK : NETDIRECT_UPNP_DOUBLENAT;
    r->upnpVerified = Nat_UpnpCheck(external, localPort, &r->upnpMappedIp, &r->upnpMappedPort);
    nat_mappedExternal = external;
    nat_mappedLocal = localPort;
    if (InterlockedCompareExchange(&nat_renewing, 1, 0) == 0) {
        thread = CreateThread(0, 0, Nat_RenewThread, 0, 0, 0);
        if (thread != 0) {
            CloseHandle(thread);
        }
    }
}

// ---------------------------------------------------------------------------
// The run
// ---------------------------------------------------------------------------
static int nat_runPort;
static int nat_runUpnp;

static DWORD WINAPI Nat_Worker(LPVOID)
{
    NetDirectNatResult r;
    WSADATA wsa;

    memset(&r, 0, sizeof(r));
    if (WSAStartup(MAKEWORD(2, 2), &wsa) == 0) {
        Nat_RunStun(&r);
        if (nat_runUpnp) {
            Nat_RunUpnp(&r, nat_runPort);
        }
        WSACleanup();
    }
    Nat_Lock();
    r.generation = nat_result.generation + 1;
    nat_result = r;
    Nat_Unlock();
    InterlockedExchange(&nat_busy, 0);
    return 0;
}

extern "C" int NetDirectNat_Start(int localPort, int wantUpnp)
{
    HANDLE thread;

    if (InterlockedCompareExchange(&nat_busy, 1, 0) != 0) {
        return 0;
    }
    nat_runPort = localPort;
    nat_runUpnp = wantUpnp;
    thread = CreateThread(0, 0, Nat_Worker, 0, 0, 0);
    if (thread == 0) {
        InterlockedExchange(&nat_busy, 0);
        return 0;
    }
    CloseHandle(thread);
    return 1;
}

extern "C" int NetDirectNat_Busy(void)
{
    return nat_busy != 0;
}

extern "C" void NetDirectNat_GetResult(NetDirectNatResult *out)
{
    Nat_Lock();
    *out = nat_result;
    Nat_Unlock();
}

// The first server the last run resolved; its answers keep matching (same
// transaction ID), and answered is cleared so the next answer is read again.
extern "C" int NetDirectNat_KeepAlive(void)
{
    int i;
    int changed = 0;

    if (nat_busy != 0) {
        return 0;
    }
    for (i = 0; i < NAT_STUN_SERVERS && nat_stun[i].ip == 0; ++i) {
    }
    if (i == NAT_STUN_SERVERS) {
        return 0;
    }
    if (nat_stun[i].answered != 0) {
        Nat_Lock();
        // A symmetric NAT gives every server its own port: nothing to compare.
        if (nat_result.stunAnswers > 0 && !nat_result.stunSymmetric &&
            (nat_stun[i].mappedIp != nat_result.stunIp || nat_stun[i].mappedPort != nat_result.stunPort)) {
            nat_result.stunIp = nat_stun[i].mappedIp;
            nat_result.stunPort = nat_stun[i].mappedPort;
            ++nat_result.generation;
            changed = 1;
        }
        Nat_Unlock();
    }
    InterlockedExchange(&nat_stun[i].answered, 0);
    Nat_StunSend(i);
    return changed;
}

// ---------------------------------------------------------------------------
// Hole punching
// ---------------------------------------------------------------------------
// v1 (8 bytes): the punch alone. v2 (12): plus a nonce the other side echoes
// in an ack, so the puncher knows the way is open both ways (roadmap part D).
static const unsigned char nat_punchMagic[8] = {'T', '6', 'P', 'U', 'N', 'C', 'H', 1};
static const unsigned char nat_punchMagic2[8] = {'T', '6', 'P', 'U', 'N', 'C', 'H', 2};
static const unsigned char nat_punchAck[8] = {'T', '6', 'P', 'A', 'C', 'K', '!', 2};
#define NAT_PUNCH_SECONDS 20
#define NAT_PUNCH_BURST 12        // first, one every 100 ms; then one a second
#define NAT_PUNCH_TARGETS 16

static volatile LONG nat_punchNoticeLock;
static unsigned int nat_punchNoticeIp;
static unsigned short nat_punchNoticePort;   // host order
static bool nat_punchNoticeNew;

// The punches in progress and the finished ones not yet reported, guarded by
// nat_punchLock (the recv hook confirms them from any thread).
typedef struct {
    int state;                // 0 free, 1 punching, 2 finished (not reported)
    unsigned int ip;          // network order
    unsigned short port;      // network order
    unsigned int nonce;
    DWORD start;
    int confirmedMs;          // -1 = no answer yet
} NatPunch;

static volatile LONG nat_punchLock;
static NatPunch nat_punches[NAT_PUNCH_TARGETS];

static DWORD WINAPI Nat_PunchThread(LPVOID param)
{
    int slot = (int)(INT_PTR)param;
    unsigned char packet[12];
    unsigned int ip;
    unsigned short port;
    int sent;
    bool done;

    while (InterlockedCompareExchange(&nat_punchLock, 1, 0) != 0) {
        Sleep(0);
    }
    ip = nat_punches[slot].ip;
    port = nat_punches[slot].port;
    memcpy(packet, nat_punchMagic2, 8);
    memcpy(packet + 8, &nat_punches[slot].nonce, 4);
    InterlockedExchange(&nat_punchLock, 0);
    for (sent = 0;; ++sent) {
        NetDirectSock_Send(ip, port, packet, (int)sizeof(packet));
        Sleep(sent < NAT_PUNCH_BURST ? 100 : 1000);
        while (InterlockedCompareExchange(&nat_punchLock, 1, 0) != 0) {
            Sleep(0);
        }
        done = nat_punches[slot].confirmedMs >= 0 || GetTickCount() - nat_punches[slot].start >= NAT_PUNCH_SECONDS * 1000;
        if (done) {
            nat_punches[slot].state = 2;
        }
        InterlockedExchange(&nat_punchLock, 0);
        if (done) {
            return 0;
        }
    }
}

extern "C" void NetDirectNat_Punch(unsigned int ip, unsigned short port)
{
    HANDLE thread;
    int slot;
    int i;

    while (InterlockedCompareExchange(&nat_punchLock, 1, 0) != 0) {
        Sleep(0);
    }
    for (i = 0, slot = -1; i < NAT_PUNCH_TARGETS; ++i) {
        if (nat_punches[i].state == 1 && nat_punches[i].ip == ip && nat_punches[i].port == htons(port)) {
            InterlockedExchange(&nat_punchLock, 0);
            return;   // already punching that one
        }
        if (nat_punches[i].state == 0 && slot < 0) {
            slot = i;
        }
    }
    if (slot >= 0) {
        nat_punches[slot].state = 1;
        nat_punches[slot].ip = ip;
        nat_punches[slot].port = htons(port);
        nat_punches[slot].nonce = Nat_Random();
        nat_punches[slot].start = GetTickCount();
        nat_punches[slot].confirmedMs = -1;
    }
    InterlockedExchange(&nat_punchLock, 0);
    if (slot < 0) {
        return;   // 16 at once: the rate limits upstream keep this from happening
    }
    thread = CreateThread(0, 0, Nat_PunchThread, (LPVOID)(INT_PTR)slot, 0, 0);
    if (thread == 0) {
        nat_punches[slot].state = 0;
        return;
    }
    CloseHandle(thread);
}

// Any packet from a peer being punched shows the way from it is open.
extern "C" void NetDirectNat_NoteFrom(unsigned int ip, unsigned short port)
{
    int i;

    while (InterlockedCompareExchange(&nat_punchLock, 1, 0) != 0) {
        Sleep(0);
    }
    for (i = 0; i < NAT_PUNCH_TARGETS; ++i) {
        if (nat_punches[i].state == 1 && nat_punches[i].confirmedMs < 0 && nat_punches[i].ip == ip &&
            nat_punches[i].port == port) {
            nat_punches[i].confirmedMs = (int)(GetTickCount() - nat_punches[i].start);
        }
    }
    InterlockedExchange(&nat_punchLock, 0);
}

extern "C" int NetDirectNat_TakePunchDone(unsigned int *ip, unsigned short *port, int *confirmedMs)
{
    int taken = 0;
    int i;

    while (InterlockedCompareExchange(&nat_punchLock, 1, 0) != 0) {
        Sleep(0);
    }
    for (i = 0; i < NAT_PUNCH_TARGETS; ++i) {
        if (nat_punches[i].state == 2) {
            *ip = nat_punches[i].ip;
            *port = ntohs(nat_punches[i].port);
            *confirmedMs = nat_punches[i].confirmedMs;
            nat_punches[i].state = 0;
            taken = 1;
            break;
        }
    }
    InterlockedExchange(&nat_punchLock, 0);
    return taken;
}

static void Nat_NotePunchFrom(unsigned int ip, unsigned short port)
{
    while (InterlockedCompareExchange(&nat_punchNoticeLock, 1, 0) != 0) {
        Sleep(0);
    }
    if (nat_punchNoticeIp != ip || nat_punchNoticePort != ntohs(port)) {
        nat_punchNoticeIp = ip;
        nat_punchNoticePort = ntohs(port);
        nat_punchNoticeNew = true;
    }
    InterlockedExchange(&nat_punchNoticeLock, 0);
}

extern "C" int NetDirectNat_TakePacket(unsigned int ip, unsigned short port, const unsigned char *data, int len)
{
    unsigned char ack[12];

    if (len == (int)sizeof(nat_punchMagic) && memcmp(data, nat_punchMagic, sizeof(nat_punchMagic)) == 0) {
        Nat_NotePunchFrom(ip, port);
        return 1;
    }
    if (len == 12 && memcmp(data, nat_punchMagic2, 8) == 0) {
        memcpy(ack, nat_punchAck, 8);
        memcpy(ack + 8, data + 8, 4);
        NetDirectSock_Send(ip, port, ack, (int)sizeof(ack));
        Nat_NotePunchFrom(ip, port);
        return 1;
    }
    if (len == 12 && memcmp(data, nat_punchAck, 8) == 0) {
        return 1;   // NetDirectNat_NoteFrom already confirmed it
    }
    return Nat_StunTake(ip, port, data, len);
}

extern "C" int NetDirectNat_TakePunchNotice(unsigned int *ip, unsigned short *port)
{
    int taken = 0;

    if (!nat_punchNoticeNew) {
        return 0;
    }
    while (InterlockedCompareExchange(&nat_punchNoticeLock, 1, 0) != 0) {
        Sleep(0);
    }
    if (nat_punchNoticeNew) {
        *ip = nat_punchNoticeIp;
        *port = nat_punchNoticePort;
        nat_punchNoticeNew = false;
        taken = 1;
    }
    InterlockedExchange(&nat_punchNoticeLock, 0);
    return taken;
}

#endif
