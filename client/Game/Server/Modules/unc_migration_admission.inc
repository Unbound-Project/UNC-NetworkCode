static int s_migrationEligibleSlots;
static int s_migrationAdmissionCapacity;

#if BO2_NOT_RETAIL && defined(_WIN32) && !defined(T6_NX)
extern "C" __declspec(dllimport) unsigned long __stdcall GetEnvironmentVariableA(const char *, char *, unsigned long);

namespace {
constexpr unsigned MigrationSlots = 18;
constexpr unsigned MigrationSeatLifetime = 45000;
struct MigrationCapability {
  unsigned char family, role;
};
struct MigrationAdmission {
  const client_t *connection;
  unsigned ip;
  ulong64 xuid;
  int challenge, qport;
  MigrationCapability capability;
};
struct MigrationSeat {
  UNC_DirectMigrationMember member;
  netadr_t endpoint;
  int challenge, qport;
  bool used;
};
MigrationAdmission migrationAdmission[MigrationSlots];
MigrationSeat migrationSeats[MigrationSlots];
unsigned migrationSeatStarted, migrationSeatEpoch;
XSESSION_INFO migrationSeatSession;
ulong64 migrationSuccessorXuid;
const client_t *migrationSeatClients;

struct MigrationConnect {
  netadr_t target;
  UNC_DirectMigrationMember member;
  XSESSION_INFO session;
  unsigned epoch, started;
  ulong64 successor;
};
MigrationConnect migrationConnect;
void (*migrationHmac)(const unsigned char *, const void *, unsigned, unsigned char *);
void (*migrationPlanAck)(int, unsigned, unsigned);

unsigned MigrationTextLength(const char *text)
{
  const char *end = text;
  while (*end) ++end;
  return static_cast<unsigned>(end - text);
}

MigrationCapability ParseMigrationCapability(const char *text)
{
  if (MigrationTextLength(text) != 5 || text[0] != '2' || text[1] != '.' || text[3] != '.' ||
      text[2] < '1' || text[2] > '4' || (text[4] != '2' && text[4] != '3'))
    return {};
  return {static_cast<unsigned char>(text[2] - '0'),
          static_cast<unsigned char>(text[2] == '1' ? text[4] - '0' : 2)};
}

bool MigrationDecimal(const char *text, unsigned &value)
{
  value = 0;
  if (!*text || (text[0] == '0' && text[1])) return false;
  for (; *text; ++text) {
    if (*text < '0' || *text > '9') return false;
    const unsigned digit = *text - '0';
    if (value > (0xffffffffu - digit) / 10u) return false;
    value = value * 10u + digit;
  }
  return true;
}

int MigrationHexDigit(char digit)
{
  if (digit >= '0' && digit <= '9') return digit - '0';
  if (digit >= 'a' && digit <= 'f') return digit - 'a' + 10;
  if (digit >= 'A' && digit <= 'F') return digit - 'A' + 10;
  return -1;
}

ulong64 MigrationRequestedXuid(const char *text)
{
  const unsigned length = MigrationTextLength(text);
  if (!length || length > 16) return 0;
  ulong64 xuid = 0;
  for (unsigned i = 0; i < length; ++i) {
    const int digit = MigrationHexDigit(text[i]);
    if (digit < 0) return 0;
    xuid = (xuid << 4) | static_cast<unsigned>(digit);
  }
  return xuid;
}

bool MigrationProofText(const char *text, unsigned char (&proof)[16])
{
  if (MigrationTextLength(text) != 32) return false;
  for (unsigned i = 0; i < 16; ++i) {
    const int high = MigrationHexDigit(text[i * 2]);
    const int low = MigrationHexDigit(text[i * 2 + 1]);
    if (high < 0 || low < 0) return false;
    proof[i] = static_cast<unsigned char>(high * 16 + low);
  }
  return true;
}

void RemoveMigrationConnectKey(char *userinfo, char *key)
{
  unsigned length;
  do {
    length = MigrationTextLength(userinfo);
    Info_RemoveKey(userinfo, key);
  } while (MigrationTextLength(userinfo) < length);
}

void MigrationWriteLE(unsigned char *out, ulong64 value, unsigned count)
{
  for (unsigned i = 0; i < count; ++i) {
    out[i] = static_cast<unsigned char>(value);
    value >>= 8;
  }
}

void MakeMigrationProof(const UNC_DirectMigrationMember &member, const XSESSION_INFO &session,
                        unsigned epoch, unsigned challenge, ulong64 successor, unsigned char *proof)
{
  unsigned char input[40] = {'u', 'n', 'c', 'm', 'i', 'g', '1'};
  for (unsigned i = 0; i < 8; ++i) input[7 + i] = session.sessionID.ab[i];
  MigrationWriteLE(input + 15, epoch, 4);
  input[19] = static_cast<unsigned char>(member.slot);
  MigrationWriteLE(input + 20, member.xuid, 8);
  MigrationWriteLE(input + 28, challenge, 4);
  MigrationWriteLE(input + 32, successor, 8);
  migrationHmac(member.token, input, sizeof(input), proof);
}

void BindMigrationCapability(client_t *client, ulong64 requested, MigrationCapability capability)
{
  const int slot = static_cast<int>(client - svs.clients);
  if (slot < 0 || slot >= MigrationSlots) return;
  migrationAdmission[slot] = {};
  const netadr_t &endpoint = client->header.netchan.remoteAddress;
  const bool identityMatches = requested && requested == client->xuid;
  // NOT RETAIL (2026-12-15): a family-1 player (PC, Android) on the internet is admitted too; Wii U stays LAN.
  const bool privateEndpoint = UNC_DirectMigrationPrivateEndpoint(endpoint) ||
                               (capability.family == 1 && UNC_DirectMigrationPeerEndpoint(endpoint));
  const bool accepted = identityMatches && privateEndpoint && capability.role;
  if (UNC_DirectMigrationLanTestEnabled() && endpoint.type == NA_IP)
    Com_Printf(0, "[migration] LAN connect slot %d announced family %u role %u accepted role %u identity-match=%d private=%d\n",
               slot, capability.family, capability.role, accepted ? capability.role : 0,
               identityMatches, privateEndpoint);
  if (!accepted) return;
  migrationAdmission[slot] = {client, endpoint.field0_0x0.inaddr, requested,
                              client->challenge, client->header.netchan.qport, capability};
}

MigrationCapability AdmittedMigrationCapability(int slot, ulong64 xuid)
{
  if (!UNC_DirectMigrationLanTestEnabled() || !svs.clients || slot < 0 ||
      slot >= MigrationSlots || slot >= svs.clientCount) return {};
  auto &record = migrationAdmission[slot];
  const client_t &client = svs.clients[slot];
  const netadr_t &endpoint = client.header.netchan.remoteAddress;
  // The retail packet path may update the translated UDP port on this
  // netchan. Preserve admission across that update only for the same
  // slot, IP, qport, connect challenge and admitted XUID.
  if (record.connection != &client || client.header.state < CS_CONNECTED ||
      record.xuid != xuid || client.xuid != xuid || record.challenge != client.challenge ||
      record.qport != client.header.netchan.qport ||
      !(UNC_DirectMigrationPrivateEndpoint(endpoint) ||
        (record.capability.family == 1 && UNC_DirectMigrationPeerEndpoint(endpoint))) ||
      record.ip != endpoint.field0_0x0.inaddr) return {};
  return record.capability;
}
}

static bool MigrationLanEnvironmentEnabled()
{
  char value[2] = {};
  return GetEnvironmentVariableA("BO2_TEST_MIGRATION_LAN", value, sizeof(value)) == 1 && value[0] == '1';
}

bool UNC_DirectMigrationLanTestEnabled()
{
  // Toeknee's QA fixture: BO2_TEST_MIGRATION_LAN=1 and unc_test_hostmigration 1 (unchanged).
  if (MigrationLanEnvironmentEnabled()) {
    dvar_t *test = Dvar_FindVar("unc_test_hostmigration");
    const char *value = test ? Dvar_GetVariantString(test) : nullptr;
    if (value && value[0] == '1' && value[1] == '\0') return true;
  }
  // MIGRATION-NORMAL-20261209 (SoldadoGhost 3a55bfd): a normal listen-server session uses the same standby
  // handoff. This only opens the session gate; every per-peer check stays: endpoint (private, or since 2026-12-15
  // any unicast for family 1, UNC_DirectMigrationPeerEndpoint), HMAC migration
  // proof, identity match, roster epoch, plan committed by the voters, checkpoint checksum/framing/frontmatter
  // before G_StageLocalMigrationCheckpoint. `unc_hostmigration 0` turns it off.
  dvar_t *off = Dvar_FindVar("unc_hostmigration");
  if (off) {
    const char *value = Dvar_GetVariantString(off);
    if (value && value[0] == '0' && value[1] == '\0') return false;
  }
  return !Com_IsDedicatedBuild_desc();
}

bool UNC_DirectMigrationPrivateEndpoint(const netadr_t &address)
{
  const auto &ip = address.field0_0x0.ip;
  return address.type == NA_IP && address.port &&
         (ip[0] == 10 || (ip[0] == 172 && ip[1] >= 16 && ip[1] <= 31) ||
          (ip[0] == 192 && ip[1] == 168) ||
          (ip[0] == 127 && ip[1] == 0 && ip[2] == 0 && ip[3] == 1));
}

bool UNC_DirectMigrationPeerEndpoint(const netadr_t &address)
{
  const auto &ip = address.field0_0x0.ip;
  return address.type == NA_IP && address.port && ip[0] != 0 && ip[0] < 224;   // not 0/8, multicast or broadcast
}

// STANDBY-20261206 (SoldadoGhost): Toeknee's follower paths test for 127.0.0.1 (his single-machine fixture).
// Two machines on one LAN are separate hosts: with the session gate open a private endpoint is accepted the same way.
bool UNC_DirectMigrationFollowerEndpoint(const netadr_t &address)
{
  const auto &ip = address.field0_0x0.ip;
  if (address.type == NA_IP && ip[0] == 127 && ip[1] == 0 && ip[2] == 0 && ip[3] == 1 && address.port) return true;
  // NOT RETAIL (2026-12-15): or a player on the internet (family 1); the roster decides who takes part.
  return UNC_DirectMigrationLanTestEnabled() && UNC_DirectMigrationPeerEndpoint(address);
}

unsigned UNC_DirectMigrationAdmittedRole(int slot, ulong64 xuid)
{
  return AdmittedMigrationCapability(slot, xuid).role;
}

unsigned UNC_DirectMigrationAdmittedFamily(int slot, ulong64 xuid)
{
  return AdmittedMigrationCapability(slot, xuid).family;
}

void UNC_DirectMigrationRegisterAdmission(
    void (*hmac)(const unsigned char *, const void *, unsigned, unsigned char *),
    void (*planAck)(int, unsigned, unsigned))
{
  migrationHmac = hmac;
  migrationPlanAck = planAck;
}

bool UNC_DirectMigrationReserveSeats(const UNC_DirectMigrationDecision &decision, int localSlot)
{
  if (!decision.rosterEpoch) return true;
  if (!UNC_DirectMigrationLanTestEnabled() || !migrationHmac) return false;
  for (auto &seat : migrationSeats) seat = {};
  for (unsigned i = 0; i < decision.survivorCount; ++i) {
    const auto &member = decision.survivors[i];
    if (member.slot != localSlot) migrationSeats[member.slot].member = member;
  }
  migrationSeatStarted = timeGetTime();
  migrationSeatEpoch = decision.rosterEpoch;
  migrationSeatSession = decision.sessionInfo;
  migrationSuccessorXuid = decision.xuid;
  migrationSeatClients = svs.clients;
  return true;
}

void UNC_DirectMigrationPrepareConnect(const UNC_DirectMigrationDecision &decision, int localSlot)
{
  migrationConnect = {};
  if (!decision.rosterEpoch || !UNC_DirectMigrationLanTestEnabled()) return;
  for (unsigned i = 0; i < decision.survivorCount; ++i) {
    if (decision.survivors[i].slot != localSlot) continue;
    migrationConnect = {decision.candidate, decision.survivors[i], decision.sessionInfo,
                        decision.rosterEpoch, timeGetTime(), decision.xuid};
    break;
  }
}

void UNC_DirectMigrationConnectInfo(char *userinfo, const netadr_t &target, int challenge)
{
  const bool enabled = UNC_DirectMigrationLanTestEnabled();
  // NOT RETAIL (2026-12-15): announce the capability to a host on the internet too (this client is family 1).
  const bool privateEndpoint = UNC_DirectMigrationPeerEndpoint(target);
  if (!enabled || !privateEndpoint) {
    if (MigrationLanEnvironmentEnabled() && target.type != NA_LOOPBACK)
      Com_Printf(0, "[migration] LAN outgoing capability skipped gate=%d address-type=%d private=%d\n",
                 enabled, target.type, privateEndpoint);
    return;
  }
  Info_SetValueForKey(userinfo, "uncMigCap", "2.1.3");
  const auto capability = ParseMigrationCapability(Info_ValueForKey(userinfo, "uncMigCap"));
  Com_Printf(0, "[migration] LAN outgoing connect announced family %u role %u\n",
             capability.family, capability.role);
  const auto &connect = migrationConnect;
  if (!migrationHmac || !connect.epoch || timeGetTime() - connect.started >= MigrationSeatLifetime ||
      clientUIActives[0].migrationState != CMSTATE_NEWHOSTCONNECT ||
      connect.target.field0_0x0.inaddr != target.field0_0x0.inaddr || connect.target.port != target.port)
    return;
  // Info_SetValueForKey prints its value on overflow. Check the complete
  // connectionless command length before passing the one-time proof to it.
  if (MigrationTextLength(userinfo) + sizeof("\\uncMigToken\\") - 1 + 32 + 10 >= 1024)
    return;
  unsigned char proof[16];
  MakeMigrationProof(connect.member, connect.session, connect.epoch, static_cast<unsigned>(challenge),
                     connect.successor, proof);
  const char hex[] = "0123456789abcdef";
  char text[33] = {};
  for (unsigned i = 0; i < sizeof(proof); ++i) {
    text[i * 2] = hex[proof[i] >> 4];
    text[i * 2 + 1] = hex[proof[i] & 15];
  }
  Info_SetValueForKey(userinfo, "uncMigToken", text);
}
#endif

void G_SetMigrationAdmissionLimits(int slots, int players)
{
#if BO2_NOT_RETAIL && defined(_WIN32) && !defined(T6_NX)
  if (!slots) migrationSeatClients = nullptr;
#endif
  s_migrationEligibleSlots = slots;
  s_migrationAdmissionCapacity = players;
}

int G_MigrationEligibleSlots(int allocated)
{
  return s_migrationEligibleSlots > 0 && s_migrationEligibleSlots < allocated
      ? s_migrationEligibleSlots : allocated;
}

int G_MigrationAdmissionCapacity()
{
  if (s_migrationAdmissionCapacity) return s_migrationAdmissionCapacity;
  return party_maxplayers ? Dvar_GetInt(party_maxplayers) : 0;
}

static int SV_CountOccupiedMigrationSeats(int slots, const client_t *except)
{
  int occupied = 0;
  for (int slot = 0; slot < slots; ++slot)
    if (&svs.clients[slot] != except && svs.clients[slot].header.state >= CS_RECONNECTING)
      ++occupied;
  return occupied;
}

int G_MigrationListingOccupancy()
{
  if (!svs.clients) return 0;
  if (!s_migrationAdmissionCapacity) return SV_CountClients();
  return SV_CountOccupiedMigrationSeats(G_MigrationEligibleSlots(svs.clientCount), nullptr);
}

static bool SV_ClientHasMigrationReservation(const client_t &client)
{
#if BO2_NOT_RETAIL && defined(_WIN32) && !defined(T6_NX)
  return client.header.state == CS_RECONNECTING && client.header.migrationState >= CS_CONNECTED &&
         client.xuid != 0;
#else
  (void)client;
  return false;
#endif
}

#if BO2_NOT_RETAIL && defined(_WIN32) && !defined(T6_NX)
static bool SV_TryLanMigrationSeat(ulong64 requested, netadr_t from, int qport, int challenge,
                                   int guid, char *userinfo, MigrationCapability capability,
                                   bool migrating, bool hasProof, const unsigned char (&proof)[16])
{
  if (!requested || migrationSeatClients != svs.clients || !migrationSeatEpoch || !svs.clients)
    return false;
  for (unsigned slot = 0; slot < MigrationSlots && slot < svs.clientCount; ++slot) {
    auto &seat = migrationSeats[slot];
    if (seat.member.xuid != requested) continue;
    auto &client = svs.clients[slot];
    if (client.xuid != requested ||
        (!seat.used && !SV_ClientHasMigrationReservation(client))) return false;
    if (seat.used && !migrating) return false;
    if (!migrating || !hasProof || !migrationHmac || !UNC_DirectMigrationLanTestEnabled() ||
        !(UNC_DirectMigrationPrivateEndpoint(from) ||
          (capability.family == 1 && UNC_DirectMigrationPeerEndpoint(from))) ||
        capability.family != seat.member.family ||
        capability.role < seat.member.role || timeGetTime() - migrationSeatStarted >= MigrationSeatLifetime)
      return true;

    unsigned char expected[16];
    MakeMigrationProof(seat.member, migrationSeatSession, migrationSeatEpoch,
                       static_cast<unsigned>(challenge), migrationSuccessorXuid, expected);
    unsigned difference = 0;
    for (unsigned i = 0; i < sizeof(expected); ++i) difference |= expected[i] ^ proof[i];
    if (difference) return true;

    if (seat.used) {
      if (client.header.state >= CS_CONNECTED && seat.challenge == challenge && seat.qport == qport &&
          NET_CompareAdrSigned(&seat.endpoint, &from) == 0)
        NET_OutOfBandPrint(NS_MAXCLIENTS, from, "connectResponseMigration");
      return true;
    }

    ReconnectMigratedClient(&client, from, qport, challenge, guid, userinfo);
    if (client.header.state >= CS_CONNECTED) {
      seat.used = true;
      seat.endpoint = from;
      seat.challenge = challenge;
      seat.qport = qport;
      BindMigrationCapability(&client, requested, capability);
      Com_Printf(25, "[migration] LAN successor admitted slot %d by reconnect proof\n", slot);
      SV_LogUNCFollowerScore(static_cast<unsigned>(slot), true);
    }
    return true;
  }
  return false;
}
#endif

static bool SV_CanSelectRosterSlot(int slot, ulong64 xuid)
{
  const auto &client = svs.clients[slot];
  if (SV_ClientHasMigrationReservation(client)) return false;
  if (!s_migrationAdmissionCapacity) return true;
  return client.header.state < CS_RECONNECTING ? slot < s_migrationAdmissionCapacity
                                               : xuid && client.xuid == xuid;
}

