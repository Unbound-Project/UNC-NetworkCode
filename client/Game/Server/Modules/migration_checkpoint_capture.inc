#include "migration_checkpoint_animation.h"
#include "migration_admission.h"
#include "migration_checkpoint_clients.h"
#include "migration_checkpoint_level.h"
#include "migration_checkpoint_path.h"
#include "migration_checkpoint_receipt.h"
#include "unc_rank_award.h"

namespace {
struct NativeMigrationSnapshot {
  SaveHeader header;
  uchar body[MigrationCheckpoint::TransferCapacity];
};
static_assert(sizeof(NativeMigrationSnapshot) == sizeof(SaveHeader) + MigrationCheckpoint::TransferCapacity);
NativeMigrationSnapshot migrationCapture;
uchar migrationCaptureScratch[MigrationCheckpoint::SegmentWriter::MaxBlockSize];
MigrationCheckpoint::ScriptSaveIds migrationCaptureIds;
}

// Called between completed server frames (or by a fixture after SV_WaitServer).
// The transport copies this staging buffer before the next capture may reuse it.
const char *G_CaptureMigrationSnapshot(const void **data, unsigned *size)
{
  using namespace MigrationCheckpoint;
  *data = nullptr;
  *size = 0;
  if (sv.state != SS_GAME || level.initializing || gScrVmPub[0].function_count) return "server frame";
  if (!Scr_CollectMigrationSaveIds(migrationCaptureIds)) return "script object graph";
  if (!G_CollectMigrationWorldSaveIds(migrationCaptureIds)) return "world script references";
  SegmentWriter writer(migrationCapture.body, sizeof(migrationCapture.body), migrationCaptureScratch);
  if (!G_WriteMigrationDvarSegment(writer)) return "saved dvars";
  if (!G_WriteMigrationServerInitSegment(writer)) return "server initialization";
  if (!writer.Begin() || !G_WriteMigrationMainStatePrefix(writer)) return "weapons or score";
  if (!G_WriteMigrationSpawnState(writer)) return "spawn points";
  if (!G_WriteMigrationGlassState(writer)) return "glass";
  if (!G_WriteMigrationPathNodes(writer)) return "navigation";
  if (!G_WriteMigrationServerClientState(writer, migrationCaptureIds) || !writer.End()) return "connected clients";
  if (!G_WriteMigrationWorldSegment(writer, migrationCaptureIds)) return "world entities";
  if (!Scr_WriteMigrationScriptSegment(writer, migrationCaptureIds)) return "script records";
  if (!G_WriteMigrationAnimationSegment(writer)) return "animation";
  if (!WriteEndMarkerSegment(writer)) return "end marker";
  const int bodySize = (int)writer.SizeWritten();
  if (!HasValidFraming(migrationCapture.body, bodySize, sizeof(migrationCapture.body))) return "framing";

  auto &header = migrationCapture.header;
  header = {};
  header.saveVersion = SaveVersion;
  header.networkProtocol = NetworkProtocol;
  header.saveType = SAVE_TYPE_INTERNAL;
  header.bodySize = bodySize;
  header.gameCheckSum = sv.checksum;
  header.saveCheckSum = Com_BlockChecksum32(migrationCapture.body, bodySize);
  // QA provenance used to verify that the promoted server resumed this frame.
  header.pad[0] = 0x554e4351;
  header.pad[1] = level.startTime;
  header.pad[2] = level.framenum;
  header.pad[3] = level.teamScores[1];
  // The successor may allocate more server seats than the donor serialized.
  const int slots = G_MigrationEligibleSlots(com_maxclients ? Dvar_GetInt(com_maxclients) : 0);
  const int capacity = G_MigrationAdmissionCapacity();
  header.pad[ServerSlotCountPad] = slots;
  header.pad[AdmissionCapacityPad] = capacity > 0 && capacity <= slots ? capacity : slots;
#if (!defined(BO2_NOT_RETAIL) || BO2_NOT_RETAIL) && defined(_WIN32) && !defined(T6_NX)
  const auto awardMatch = SV_GetUNCRankMatchId();
  header.pad[UNCRankAward::MatchLowPad] = awardMatch.low;
  header.pad[UNCRankAward::MatchHighPad] = awardMatch.high;
#endif
  header.saveId = migGlob.migrationCount + 1;
  header.scrCheckSum[0] = gScrVarPub[0].checksum;
  header.scrCheckSum[1] = gScrCompilePub[0].programLen;
  header.scrCheckSum[2] = gScrVarPub[0].endScriptBuffer - gScrVarPub[0].programBuffer;
  I_strncpyz(header.mapName, Dvar_GetString(sv_mapname), (int)sizeof(header.mapName));
  I_strncpyz(header.gametype, sv.gametype, (int)sizeof(header.gametype));
  if (!header.mapName[0] || !header.gametype[0]) return "map or gametype";
#if (!defined(BO2_NOT_RETAIL) || BO2_NOT_RETAIL) && defined(_WIN32) && !defined(T6_NX)
  if (SV_UNCFollowerStatsTestEnabled())
    for (int slot = 0; slot < capacity; ++slot) SV_LogUNCFollowerScore(static_cast<unsigned>(slot), false);
#endif
  *data = &migrationCapture;
  *size = sizeof(header) + bodySize;
  return nullptr;
}

#if BO2_NOT_RETAIL && defined(_WIN32) && !defined(T6_NX)
// Only a Windows listen client registers these callbacks. The engine library
// can also be linked by a dedicated server which has no client transport.
static bool (*migrationDue)();
static bool (*migrationPublish)(const void *, unsigned);
static bool (*migrationHandoff)(bool);
static bool (*migrationManual)();
static bool (*migrationAttachListing)(SaveHeader &);
void G_RegisterMigrationTransport(bool (*due)(), bool (*publish)(const void *, unsigned),
                                  bool (*handoff)(bool), bool (*manual)(), bool (*attachListing)(SaveHeader &))
{
  migrationDue = due;
  migrationPublish = publish;
  migrationHandoff = handoff;
  migrationManual = manual;
  migrationAttachListing = attachListing;
}

bool G_TryDirectManualTransfer()
{
  return migrationManual && migrationManual();
}

bool G_TryDirectHostHandoff()
{
  return migrationHandoff && migrationHandoff(false);
}
void G_LogMigrationZombieSeats(const char *phase)
{
  if (!level.clients || level.maxclients <= 0 || level.maxclients > 18) return;
  int round = -1;
  const auto root = gScrVarPub[SCRIPTINSTANCE_SERVER].levelId;
  for (unsigned key = 1; root && key < gCanonicalStringTableCount; ++key) {
    auto *name = gCanonicalStringTable[key];
    if (!name || I_strcmp(name, (char *)"round_number") != 0) continue;
    const auto id = FindVariable(SCRIPTINSTANCE_SERVER, root, key);
    if (id) {
      const auto &entry = gScrVarGlob[SCRIPTINSTANCE_SERVER].childVariableValue[id];
      if (entry.type == VAR_INTEGER) round = entry.u.u.intValue;
    }
    break;
  }
  for (int slot = 0; slot < level.maxclients; ++slot) {
    const auto &client = level.clients[slot];
    const int serverState = svs.clients && slot < svs.clientCount ? svs.clients[slot].header.state : -1;
    Com_Printf(0, "[migration] QA zombies %s slot=%d round=%d team=%d session=%d health=%d entityHealth=%d serverState=%d\n",
               phase, slot, round, client.sess.cs.team, client.sess.sessionState,
               client.ps.stats[STAT_HEALTH], g_entities[slot].health, serverState);
  }
}

void G_PublishMigrationFrame()
{
  if (!migrationDue || !migrationPublish || !migrationAttachListing || !migrationDue()) return;
  const void *data = nullptr;
  unsigned size = 0;
  const char *failure = G_CaptureMigrationSnapshot(&data, &size);
  if (failure) {
    Com_Printf(26, "[migration] No snapshot: %s\n", failure);
    return;
  }
  if (migrationAttachListing(migrationCapture.header)) migrationPublish(data, size);
}
#endif
