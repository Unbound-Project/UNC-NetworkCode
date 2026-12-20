// Opt-in direct peer voice. Stock v framing / Speex NB, native PCM device bridge.
// No discovery service, new socket, central forwarding, recording or cloud API.
#include "full_prelude.h"
#include "unc_voice_device.h"
#include "unc_voice_packet.h"
#include "unc_voice_codec.h"
#include "unc_voice_input.h"
extern bool NET_IsDirectAdr_NotRetail(netadr_t *adr);

extern bool UNCVoice_IsRelay(unsigned int ip, unsigned short hostPort);
namespace {
struct VoiceLock { VoiceLock(){ UNCVoiceCodec_Lock(); } ~VoiceLock(){ UNCVoiceCodec_Unlock(); } };
dvar_t *enabled, *micDevice, *outputDevice, *micGain, *outputVolume, *optionsTest, *openMic;
dvar_t *statusVar, *peakVar, *micNameVar, *outputNameVar, *txVar, *rxVar, *pttVar, *routesVar;
int txFrames, rxFrames;
unsigned int lastActivity;
unsigned int captureFailedAt;
unsigned int connectivityLastSent[18];
unsigned int connectivityLastReceived[18];
unsigned int connectivityTx, connectivityRx, voiceSeen;
const char *receiveReason = "none";
const char *lastStatus;
int previousMic = -2, previousOutput = -2;
dvar_t *voiceFloat(const char *name, float value, float lo, float hi) {
    DvarValue v = {}; DvarLimits d = {};
    v.value = value; d.value.min = lo; d.value.max = hi;
    return Dvar_RegisterVariant((char *)name, DVAR_TYPE_FLOAT, 1, v, d, (char *)"Voice input/playback level");
}
void initSettings() {
    if (enabled) return;
    enabled = _Dvar_RegisterBool((char *)"unc_voice_p2p", false, 1, (char *)"Enable direct voice using push-to-talk or opt-in open microphone in registered sessions");
    optionsTest = _Dvar_RegisterBool((char *)"unc_voice_options_test", false, 0, (char *)"Transient Voice Chat Options microphone test; PTT only, no transmission");
    openMic = _Dvar_RegisterBool((char *)"unc_voice_open_mic", false, 1, (char *)"Opt-in open microphone in registered voice sessions; paused while game is unfocused");
    micDevice = _Dvar_RegisterInt((char *)"unc_voice_mic_device", -1, -1, 127, 1, (char *)"Microphone: -1 system default, otherwise Windows input device index");
    outputDevice = _Dvar_RegisterInt((char *)"unc_voice_output_device", -1, -1, 127, 1, (char *)"Voice speakers: -1 system default, otherwise Windows output device index");
    micGain = voiceFloat("unc_voice_mic_gain", 1.0f, 0.0f, 2.0f);
    outputVolume = voiceFloat("unc_voice_output_volume", 1.0f, 0.0f, 1.0f);
    statusVar = _Dvar_RegisterString((char *)"unc_voice_status", (char *)"Voice disabled", 0x40, (char *)"Current voice capture/route status");
    micNameVar = _Dvar_RegisterString((char *)"unc_voice_mic_name", (char *)"System default microphone", 0x40, (char *)"Selected microphone");
    outputNameVar = _Dvar_RegisterString((char *)"unc_voice_output_name", (char *)"System default speakers", 0x40, (char *)"Selected voice output");
    peakVar = _Dvar_RegisterInt((char *)"unc_voice_peak", 0, 0, 100, 0x40, (char *)"Microphone peak percent (session or explicit PTT Options test)");
    txVar = _Dvar_RegisterInt((char *)"unc_voice_tx_frames", 0, 0, 0x7fffffff, 0x40, (char *)"Encoded voice frames successfully sent");
    rxVar = _Dvar_RegisterInt((char *)"unc_voice_rx_frames", 0, 0, 0x7fffffff, 0x40, (char *)"Voice frames decoded for playback");
    pttVar = _Dvar_RegisterBool((char *)"unc_voice_ptt", false, 0x40, (char *)"Stock +talk input is held");
    routesVar = _Dvar_RegisterInt((char *)"unc_voice_routes", 0, 0, 18, 0x40, (char *)"Eligible direct voice recipients");
}
void status(const char *text, bool pressed, int routes);
void *encoder;
struct Talker { void *decoder; ulong64 xuid; unsigned int window; int packets; };
Talker talkers[18];
SessionData *lastSession;
bool lastActive;
bool failedCapture;
const char *captureFailure = "Microphone unavailable - release PTT to retry";

SessionData *session() {
    if (g_lobbyData.inParty && g_lobbyData.party_systemActive == 1) return g_lobbyData.session;
    if (g_partyData.inParty && g_partyData.party_systemActive == 1) return g_partyData.session;
    if ((int)clientUIActives[0].connectionState >= 4) return &g_serverSession;
    return 0;
}
bool active() {
    dvar_t *dedi = Dvar_FindVar((char *)"dedicated");
    return enabled && Dvar_GetBool(enabled) && (!dedi || !Dvar_GetInt(dedi)) &&
           (!cl_voice || Dvar_GetBool(cl_voice));
}
int localUser(SessionData *s) {
    if (!s) return -1;
    ulong64 id = 0;
    // The PC has exactly one s_winUserData record. Frontend client mappings
    // can be INVALID_CONTROLLER_PORT; never index that record with -1.
    Live_Base_UserGetXuid(CONTROLLER_INDEX_0, &id);
    return id ? (int)Session_FindRegisteredUser(s, id) : -1;
}
int hostUser(SessionData *s) {
    if (g_partyData.inParty && g_partyData.session == s) return (int)g_partyData.currentHost.hostNum;
    if (g_lobbyData.inParty && g_lobbyData.session == s) return (int)g_lobbyData.currentHost.hostNum;
    return 0;
}
void status(const char *text, bool pressed, int routes) {
    if (!pressed && UNCVoiceDevice_OutputError()) text = "Voice playback unavailable - choose an output device";
    if (lastStatus != text) { Dvar_SetStringFromSource(statusVar, (char *)text); lastStatus = text; }
    Dvar_SetIntFromSource(peakVar, UNCVoiceDevice_Peak(), DVAR_SOURCE_INTERNAL);
    Dvar_SetIntFromSource(txVar, txFrames, DVAR_SOURCE_INTERNAL);
    Dvar_SetIntFromSource(rxVar, rxFrames, DVAR_SOURCE_INTERNAL);
    Dvar_SetBool(pttVar, pressed);
    Dvar_SetIntFromSource(routesVar, routes, DVAR_SOURCE_INTERNAL);
    static unsigned int loggedAt, loggedSeen;
    static SessionData *loggedSession;
    static const char *loggedText, *loggedReceive;
    static int loggedPressed=-1, loggedRoutes=-1, loggedSlot=-2, loggedFlags=-1;
    const int slot=localUser(lastSession);
    const int flags=(g_lobbyData.inParty ? 1:0) | ((int)g_lobbyData.party_systemActive<<1) |
        (g_partyData.inParty ? 8:0) | ((int)g_partyData.party_systemActive<<4) |
        ((int)clientUIActives[0].connectionState<<8);
    const unsigned int now=timeGetTime();
    const bool changed=loggedText!=text || loggedReceive!=receiveReason || loggedSession!=lastSession ||
        loggedPressed!=(int)pressed || loggedRoutes!=routes || loggedSlot!=slot || loggedFlags!=flags;
    if ((!loggedAt || now-loggedAt>=500) && (changed || (voiceSeen!=loggedSeen && now-loggedAt>=5000))) {
        const char *which=!lastSession ? "none":lastSession==g_lobbyData.session ? "lobby":
            lastSession==g_partyData.session ? "party":lastSession==&g_serverSession ? "server":"other";
        Com_Printf(0x26,(char *)"[voice] state=%s enabled=%d stock=%d ptt=%d session=%s slot=%d host=%d routes=%d capture=%d peak=%d tx=%d rx=%d seen=%u lastRx=%s vt=%u/%u lobby=%d/%d party=%d/%d clState=%d micerr=%u outerr=%u\n",
            text,(int)Dvar_GetBool(enabled),cl_voice ? (int)Dvar_GetBool(cl_voice):-1,(int)pressed,which,slot,
            lastSession ? hostUser(lastSession):-1,routes,(int)UNCVoiceDevice_Capturing(),UNCVoiceDevice_Peak(),
            txFrames,rxFrames,voiceSeen,receiveReason,connectivityTx,connectivityRx,
            (int)g_lobbyData.inParty,(int)g_lobbyData.party_systemActive,(int)g_partyData.inParty,(int)g_partyData.party_systemActive,
            (int)clientUIActives[0].connectionState,UNCVoiceDevice_Error(),UNCVoiceDevice_OutputError());
        loggedAt=now;loggedSeen=voiceSeen;loggedSession=lastSession;loggedText=text;loggedReceive=receiveReason;
        loggedPressed=pressed;loggedRoutes=routes;loggedSlot=slot;loggedFlags=flags;
    }
}
bool allowed(SessionData *s, int recipient) {
    if (recipient < 0 || recipient >= 18 || !s->dyn.users[recipient].registered) return false;
    // The stock gate owns team/dead/spectator/recent-kill talkFlags. Its in-game
    // arm dereferences nextSnap, so fail closed while the first snapshot loads.
    if ((int)clientUIActives[0].connectionState >= 9 && demo.state != DEMO_STATE_PLAYING &&
        (!cgArray || (clientUIActives[0].migrationState == CMSTATE_INACTIVE && !cgArray->nextSnap))) return false;
    return CG_ShouldSendPeerVoiceData(s, LOCAL_CLIENT_0, (ClientNum_t)recipient);
}
bool direct(netadr_t a) {
    return a.type == NA_IP && NET_IsDirectAdr_NotRetail(&a) && !UNCVoice_IsRelay((unsigned int)a.field0_0x0.inaddr,
                                               a.port);
}
netadr_t hostAddress(SessionData *s, int host) {
    if (g_lobbyData.inParty && g_lobbyData.session == s && direct(g_lobbyData.currentHost.addr)) return g_lobbyData.currentHost.addr;
    if (g_partyData.inParty && g_partyData.session == s && direct(g_partyData.currentHost.addr)) return g_partyData.currentHost.addr;
    if (s == &g_serverSession && (int)clientUIActives[0].connectionState >= 4 && direct(clientConnections->serverAddress)) return clientConnections->serverAddress;
    return s->dyn.users[host].addr;
}
bool sendVoice(netadr_t address, const uchar *payload, int size) {
    if (size < 1 || size > 1260) return false;
    uchar framed[1264] = {255, 255, 255, 255};
    for (int i = 0; i < size; ++i) framed[4 + i] = payload[i];
    // Stack buffer avoids the recovered NET_OutOfBandVoiceData shared scratch.
    return NET_SendPacket(NS_CLIENT1, size + 4, framed, address);
}
void connectivityFrame(SessionData *s, int me) {
    const unsigned int now=timeGetTime();
    const int host=hostUser(s);
    for (int i=0;i<18;++i) {
        const ClientInfo &peer=s->dyn.users[i];
        if (i==me || !peer.registered || !peer.xuid) continue;
        netadr_t destination=i==host ? hostAddress(s,host):peer.addr;
        if (!direct(destination) || (connectivityLastSent[i] && now-connectivityLastSent[i]<15000)) continue;
        connectivityLastSent[i]=now;
        const uchar test[4]={'v','t',0,(uchar)me};
        if (sendVoice(destination,test,sizeof(test))) ++connectivityTx;
    }
}
bool receiveConnectivity(netadr_t *from, uchar *data, int len) {
    if (!UNCVoice_ValidConnectivityPacket(data,len)) { receiveReason="invalid connectivity packet"; return true; }
    SessionData *s=session();
    if (!active() || !s || !direct(*from)) { receiveReason="connectivity inactive/session/route"; return true; }
    const int who=data[10], me=localUser(s), host=hostUser(s);
    const ClientInfo &peer=s->dyn.users[who];
    if (me<0 || me>=18 || who==me || !peer.registered || !peer.xuid) { receiveReason="connectivity registration"; return true; }
    netadr_t expected=who==host ? hostAddress(s,host):peer.addr;
    if (!direct(expected) || !UNCVoice_PeerEndpointMatches((unsigned int)expected.field0_0x0.inaddr,expected.port,
            (unsigned int)from->field0_0x0.inaddr,from->port)) { receiveReason="connectivity source mismatch"; return true; }
    const unsigned int now=timeGetTime();
    if (connectivityLastReceived[who] && now-connectivityLastReceived[who]<1000) { receiveReason="connectivity rate limit"; return true; }
    connectivityLastReceived[who]=now;
    const unsigned int bits=(unsigned int)Session_GetConnectivityBitsForClientAddress(s,(ClientNum_t)who);
    CL_UpdateConnectivityBits(LOCAL_CLIENT_0,s,(int)(bits | (unsigned int)s->dyn.voiceConnectivityBits));
    ++connectivityRx;receiveReason="connectivity accepted";
    return true;
}
void closeVoice() {
    UNCVoiceDevice_Close();
    if (encoder) UNCVoiceCodec_Destroy(encoder);
    encoder = 0;
    for (int i = 0; i < 18; ++i) {
        if (talkers[i].decoder) {
            UNCVoiceCodec_Destroy(talkers[i].decoder);
        }
        talkers[i] = Talker{};
        s_clientTalkTime[i] = -1000;
    }
    failedCapture = false;
    lastActivity = 0;
    for (int i=0;i<18;++i) { connectivityLastSent[i]=0; connectivityLastReceived[i]=0; }
}
}
extern "C" void UNCVoice_InitSettings() { VoiceLock lock; initSettings(); }
extern "C" int UNCVoice_DeviceCount(int output) { VoiceLock lock; return UNCVoiceDevice_Count(output != 0); }
extern "C" int UNCVoice_DeviceName(int output, int index, char *out, int size) { VoiceLock lock; return UNCVoiceDevice_Name(output != 0, index, out, size); }
extern "C" bool UNCVoice_LocalTalking() {
    VoiceLock lock;
    return UNCVoice_ShouldShowLocalTalk(active() && lastActive && UNCVoiceDevice_Capturing(),
        UNCVoiceDevice_Foreground(), optionsTest && Dvar_GetBool(optionsTest), timeGetTime(), lastActivity);
}

void UNCVoice_Frame() {
    VoiceLock lock;
    initSettings();
    int inputId = Dvar_GetInt(micDevice), outputId = Dvar_GetInt(outputDevice);
    if (inputId != previousMic || outputId != previousOutput) {
        UNCVoiceDevice_Select(inputId, outputId); failedCapture = false;
        previousMic = inputId; previousOutput = outputId;
        char name[128];
        if (UNCVoiceDevice_Name(false, inputId, name, sizeof(name))) Dvar_SetStringFromSource(micNameVar, name);
        else Dvar_SetStringFromSource(micNameVar, (char *)"Selected microphone unavailable");
        if (UNCVoiceDevice_Name(true, outputId, name, sizeof(name))) Dvar_SetStringFromSource(outputNameVar, name);
        else Dvar_SetStringFromSource(outputNameVar, (char *)"Selected voice output unavailable");
    }
    UNCVoiceDevice_Levels(Dvar_GetFloat(micGain), Dvar_GetFloat(outputVolume));
    static bool checked;
    if (!checked) {
        checked = true;
        dvar_t *test = Dvar_FindVar((char *)"unc_voice_selftest");
        if (test && Dvar_GetBool(test)) {
            void *enc = UNCVoiceCodec_Create(1), *dec = UNCVoiceCodec_Create(0);
            bool ok = enc && dec;
            float energy = 0;
            for (int n = 0; ok && n < 20; ++n) {
                short in[160], out[160]; char wire[255];
                for (int i = 0; i < 160; ++i) in[i] = ((i + n * 160) % 20 < 10) ? 3000 : -3000;
                int size = UNCVoiceCodec_Encode(enc, in, wire);
                ok = size > 0 && size <= 255 && UNCVoiceCodec_Decode(dec, wire, size, out) == 0;
                if (ok) for (int i = 0; i < 160; ++i) energy += out[i] < 0 ? -out[i] : out[i];
            }
            UNCVoiceCodec_Destroy(enc); UNCVoiceCodec_Destroy(dec);
            Com_Printf(0x26, (char *)"[voice] codec selftest %s: 20 frames, decoded energy %.1f\n", ok && energy > 1000 ? "PASS" : "FAIL", energy);
        }
    }
    SessionData *s = session();
    const bool testing = Dvar_GetBool(optionsTest);
    bool on = active() && s && !testing;
    if (s != lastSession || on != lastActive) closeVoice();
    lastSession = s; lastActive = on;
    bool pressed = playersKb[0][0x2c].active;
    if (!UNCVoiceDevice_Foreground()) {
        // Focus loss must not reopen the microphone on return without a new PTT press.
        // This recovered IN_KeyUp has no retail -1/reset convention.
        UNCVoice_ClearHeldTalk(playersKb[0][0x2c]);
        UNCVoiceDevice_Capture(false); status("Game is not focused", false, 0); return;
    }
    if (testing && active()) {
        if (!pressed) failedCapture = false;
        const bool capture = UNCVoice_ShouldTestMicrophone(testing, active(), true, pressed) && !failedCapture;
        if (!UNCVoiceDevice_Capture(capture)) failedCapture = true;
        if (failedCapture) { status("Microphone test unavailable - release PTT to retry", pressed, 0); return; }
        short pcm[160];
        for (int n=0;n<8 && UNCVoiceDevice_Read(pcm);++n) {} // Meter only; no codec or network use.
        status(pressed ? "Microphone test - no transmission" : "Microphone test - hold PTT (no transmission)", pressed, 0);
        return;
    }
    if (!on) {
        UNCVoiceDevice_Capture(false);
        status(!active() ? "Voice disabled - enable in Voice Settings" : "Not in a voice session", pressed, 0);
        return;
    }
    int me = localUser(s);
    if (me < 0 || me >= 18) { UNCVoiceDevice_Capture(false); status("Waiting for local voice registration", pressed, 0); return; }
    connectivityFrame(s,me);
    for (int i = 0; i < 18; ++i) if (talkers[i].decoder && CL_ShouldIgnorePlayer(s, (ClientNum_t)i)) UNCVoiceDevice_StopTalker(i);
    unsigned int mask = 0;
    for (int i = 0; i < 18; ++i) if (i != me && s->dyn.users[i].xuid && allowed(s, i)) mask |= 1u << i;
    int host = hostUser(s), routes = 0;
    netadr_t hostEndpoint = {};
    if (host >= 0 && host < 18) hostEndpoint = hostAddress(s, host);
    if (host >= 0 && host < 18 && s->dyn.users[host].registered && s->dyn.users[host].xuid) for (int i = 0; i < 18; ++i)
        if ((mask & (1u << i)) && (me == host ? direct(s->dyn.users[i].addr) : direct(hostEndpoint))) ++routes;
    const bool open = Dvar_GetBool(openMic);
    const bool requested = UNCVoice_ShouldCaptureSession(active(), true, true, pressed, open);
    if (!requested || (open && failedCapture && timeGetTime()-captureFailedAt>=3000)) failedCapture = false;
    if (!UNCVoiceDevice_Capture(requested && !failedCapture)) {
        failedCapture = true;
        captureFailedAt = timeGetTime();
        captureFailure = open ? "Microphone unavailable - check input device" : "Microphone unavailable - release PTT to retry";
        Com_PrintWarning(0x26, (char *)"[voice] microphone error %u; %s\n", UNCVoiceDevice_Error(), captureFailure);
    }
    if (!requested) {
        if (!UNCVoiceDevice_Count(false) || inputId >= UNCVoiceDevice_Count(false)) status("Microphone not found - choose an input device", false, routes);
        else status(routes ? "Ready - hold the Push to Talk key" : "No eligible direct voice route", false, routes);
        return;
    }
    if (failedCapture) { status(captureFailure, pressed, routes); return; }
    if (!encoder) {
        encoder = UNCVoiceCodec_Create(1);
        if (!encoder) { UNCVoiceDevice_Capture(false); failedCapture = true;
            captureFailedAt = timeGetTime();
            captureFailure = "Voice codec unavailable - install unc_voice_codec.dll";
            status(captureFailure, pressed, routes);
            Com_PrintWarning(0x26, (char *)"[voice] codec DLL unavailable; voice disabled\n"); return; }
    }
    status(routes ? (open ? "Open microphone - active" : "Push to Talk - microphone active") : "Microphone active - no eligible direct route", pressed, routes);
    short pcm[160];
    for (int n = 0; n < 8 && UNCVoiceDevice_Read(pcm); ++n) {
        if (UNCVoiceDevice_Peak() >= 2) lastActivity = timeGetTime();
        uchar packet[264] = {'v', 0};
        int size = UNCVoiceCodec_Encode(encoder, pcm, (char *)packet + 9);
        if (size < 1 || size > 255) continue;
        packet[2] = (uchar)me; packet[7] = 1; packet[8] = (uchar)size;
        if (host < 0 || host >= 18) continue;
        bool sent = false;
        for (int i = 0; i < 18; ++i) {
            ClientInfo &u = s->dyn.users[i];
            if (i == me || !u.registered || !u.xuid) continue;
            if (me != host && i != host) continue;
            netadr_t destination = me == host ? u.addr : hostEndpoint;
            if (!direct(destination)) continue;
            if (!mask || (me == host && !(mask & (1u << i)))) continue;
            // Direct delivery/each forwarded copy uses stock mask zero. Only
            // the client-to-host transit copy carries intended recipients.
            unsigned int recipients = me == host ? 0 : mask;
            UNCVoice_WriteRecipientMask(packet + 3, recipients);
            sent = sendVoice(destination, packet, size + 9) || sent;
        }
        if (sent && txFrames < 0x7fffffff) ++txFrames;
    }
}

// Called from the direct UDP filter. Consume v packets here instead of exposing
// the recovered peer-forwarding decoder to arbitrary packet lengths/slot IDs.
bool UNCVoice_Receive(netadr_t *from, uchar *data, int len) {
    if (!data || len < 9 || data[3] != 255 || data[4] != 255 || data[5] != 255 || data[6] != 255 ||
        data[7] != 'v' || (data[8] != 0 && data[8] != 't')) return false;
    VoiceLock lock;
    if (voiceSeen < 0x7fffffffu) ++voiceSeen;
    if (data[8]=='t') return receiveConnectivity(from,data,len);
    SessionData *s = session();
    if (!active()) { receiveReason="voice disabled"; return true; }
    if (!s) { receiveReason="no voice session"; return true; }
    if (!direct(*from)) { receiveReason="non-direct voice source"; return true; }
    if (!UNCVoice_ValidPacket(data,len)) { receiveReason="invalid voice packet"; return true; }
    int who = data[9], count = data[14], me = localUser(s);
    if (who >= 18 || me < 0 || me >= 18 || who == me || count < 1 || count > 40) { receiveReason="voice registration/slot"; return true; }
    int host = hostUser(s);
    if (host < 0 || host >= 18) { receiveReason="voice host slot"; return true; }
    ClientInfo &u = s->dyn.users[who];
    ClientInfo &source = s->dyn.users[me == host ? who : host];
    const netadr_t sourceEndpoint = me == host ? source.addr : hostAddress(s, host);
    if (!u.registered || !u.xuid || !source.registered || !direct(sourceEndpoint) ||
        !UNCVoice_PeerEndpointMatches((unsigned int)sourceEndpoint.field0_0x0.inaddr,sourceEndpoint.port,
            (unsigned int)from->field0_0x0.inaddr,from->port)) { receiveReason="voice source/identity mismatch"; return true; }
    const unsigned int mask = UNCVoice_ReadRecipientMask(data + 10);
    if (mask & ~0x3ffffu) { receiveReason="invalid recipient mask (UNC requires LE)"; return true; }
    const bool deliver = UNCVoice_DeliverLocally(mask, me);
    int pos;
    Talker &t = talkers[who];
    if (t.decoder && t.xuid != u.xuid) {
        UNCVoiceCodec_Destroy(t.decoder); t = Talker{};
    }
    unsigned int now = timeGetTime();
    if (now - t.window >= 1000) { t.window = now; t.packets = 0; }
    if ((t.packets += count) > 75) { receiveReason="voice frame rate limit"; return true; }
    if (me == host) {
        // Transit is independent of whether the host is a local recipient.
        // Clear the forwarded mask exactly as native CL_VoicePacket does.
        const unsigned int forwarding = UNCVoice_ForwardRecipients(mask, me, who);
        uchar forwarded[1260];
        const int bytes = len - 9;
        if (bytes > (int)sizeof(forwarded)) { receiveReason="forwarding packet too large"; return true; }
        for (int i = 0; i < bytes; ++i) forwarded[i] = data[7 + i];
        for (int i = 3; i < 7; ++i) forwarded[i] = 0;
        for (int i = 0; i < 18; ++i) {
            ClientInfo &recipient = s->dyn.users[i];
            if ((forwarding & (1u << i)) && recipient.registered && recipient.xuid && direct(recipient.addr))
                sendVoice(recipient.addr, forwarded, bytes);
        }
    }
    if (!deliver) { receiveReason="local slot not a recipient"; return true; }
    if (CL_ShouldIgnorePlayer(s, (ClientNum_t)who)) { receiveReason="speaker muted or ignored"; UNCVoiceDevice_StopTalker(who); return true; }
    if (!t.decoder) {
        t.decoder = UNCVoiceCodec_Create(0);
        if (!t.decoder) { receiveReason="voice decoder unavailable"; return true; }
        t.xuid = u.xuid;
    }
    pos = 15;
    for (int i = 0; i < count; ++i) {
        int size = data[pos++]; short pcm[160];
        int result = UNCVoiceCodec_Decode(t.decoder, (char *)data + pos, size, pcm); pos += size;
        if (result != 0) { receiveReason="codec decode failed"; continue; }
        receiveReason="voice decoded";
        UNCVoiceDevice_Play(who, pcm);
        if (rxFrames < 0x7fffffff) ++rxFrames;
        s_clientTalkTime[who] = (int)(timeGetTime() - sys_timeBase);
    }
    return true;
}

void UNCVoice_Shutdown() {
    VoiceLock lock;
    closeVoice(); lastSession = 0; lastActive = false;
}
