#include "migration_checkpoint_level.h"

namespace {

using MigrationCheckpoint::ScriptSaveIds;
using MigrationCheckpoint::SegmentWriter;

template <typename T, size_t N>
constexpr unsigned WorldCount(const T (&)[N])
{
  return N;
}

template <typename T>
bool WorldIndex(const T *pointer, const T *base, unsigned count, unsigned &encoded)
{
  encoded = 0;
  if (!pointer) return true;
  const auto address = reinterpret_cast<size_t>(pointer);
  const auto start = reinterpret_cast<size_t>(base);
  if (!base || address < start) return false;
  const auto offset = address - start;
  if (offset % sizeof(T) || offset / sizeof(T) >= count) return false;
  encoded = static_cast<unsigned>(offset / sizeof(T)) + 1;
  return true;
}

template <typename T>
T WorldWord(const uchar *data)
{
  T value{};
  auto *bytes = reinterpret_cast<uchar *>(&value);
  for (unsigned i = 0; i < sizeof(value); ++i) bytes[i] = data[i];
  return value;
}

bool WriteWorldString(SegmentWriter &writer, const char *text, unsigned limit)
{
  if (!text) return false;
  unsigned length = 0;
  while (length < limit && text[length]) ++length;
  return length < limit && writer.Write(text, length + 1);
}

bool EncodeWorldField(const saveField_t &field, const uchar *source, uchar *target,
                      const ScriptSaveIds &ids)
{
  unsigned encoded = 0;
  switch (field.type) {
  case SF_STRING:
    encoded = WorldWord<ushort>(source) ? 1 : 0;
    break;
  case SF_ENTITY:
    if (!WorldIndex(WorldWord<gentity_t *>(source), g_entities, WorldCount(g_entities), encoded))
      return false;
    break;
  case SF_ENTHANDLE:
    encoded = WorldWord<EntHandle>(source).number;
    if (encoded > WorldCount(g_entities)) return false;
    break;
  case SF_CLIENT:
    if (!WorldIndex(WorldWord<gclient_t *>(source), level.clients, level.maxclients, encoded))
      return false;
    break;
  case SF_ACTOR:
    if (!WorldIndex(WorldWord<actor_t *>(source), level.actors, 32, encoded)) return false;
    break;
  case SF_SENTIENT:
    if (!WorldIndex(WorldWord<sentient_t *>(source), level.sentients, 72, encoded)) return false;
    break;
  case SF_SENTIENTHANDLE:
    encoded = WorldWord<SentientHandle>(source).number;
    if (encoded > 72) return false;
    break;
  case SF_VEHICLE:
    if (!WorldIndex(WorldWord<vehicle_t *>(source), level.vehicles, 16, encoded)) return false;
    break;
  case SF_TURRETINFO:
    if (!WorldIndex(WorldWord<TurretInfo *>(source), level.turrets, 32, encoded)) return false;
    break;
  case SF_DESTRUCTIBLE:
    if (!WorldIndex(WorldWord<Destructible *>(source), s_destructibles,
                    WorldCount(s_destructibles), encoded)) return false;
    break;
  case SF_THREAD: {
    ushort thread = 0;
    if (!ids.Resolve(WorldWord<ushort>(source), thread)) return false;
    encoded = thread;
    break;
  }
  case SF_PATHNODE:
    if (!WorldIndex(WorldWord<pathnode_t *>(source), gameWorldMp.path.nodes,
                    g_path.actualNodeCount, encoded)) return false;
    break;
  case SF_ANIMSCRIPT: {
    const auto *script = WorldWord<scr_animscript_t *>(source);
    if (!script) break;
    // ReadField reserves -1 for the embedded actor-specific record.
    if (script == reinterpret_cast<const scr_animscript_t *>(source + 8)) {
      encoded = 0xffffffffu;
      break;
    }
    // The Windows reader bases indices at g_scr_data + 4332. Only resolve
    // script records belonging to this live g_scr_data instance.
    const auto address = reinterpret_cast<size_t>(script);
    const auto base = reinterpret_cast<size_t>(&g_scr_data);
    if (address <= base + 4332 || address >= base + sizeof(g_scr_data)) return false;
    const auto offset = address - base - 4332;
    if (offset % sizeof(scr_animscript_t)) return false;
    encoded = static_cast<unsigned>(offset / sizeof(scr_animscript_t));
    break;
  }
  case SF_ANIMTREE: {
    const auto *tree = WorldWord<XAnimTree_s *>(source);
    if (!tree) break;
    if (tree->anims == s_dogAnims && s_dogAnims) {
      encoded = 0xffffffffu;
      break;
    }
    const auto &assets = gScrAnimPub[SCRIPTINSTANCE_SERVER].xanim_lookup[1];
    for (unsigned index = 1; tree->anims && index < WorldCount(assets); ++index) {
      if (assets[index].anims == tree->anims) {
        encoded = index;
        break;
      }
    }
    if (!encoded) return false;
    break;
  }
  case SF_TYPE_TAG_INFO:
  case SF_TYPE_SCRIPTED:
    encoded = WorldWord<void *>(source) ? 1 : 0;
    break;
  case SF_MODELUSHORT:
    encoded = WorldWord<ushort>(source);
    if (encoded >= WorldCount(level.modelMap)) return false;
    break;
  case SF_MODELINT:
    encoded = WorldWord<unsigned>(source);
    if (encoded >= WorldCount(level.modelMap)) return false;
    break;
  case SF_SCRIPTFUNCTION:
    break;
  default:
    return false;
  }
  const unsigned width = field.type == SF_STRING || field.type == SF_THREAD ||
                         field.type == SF_MODELUSHORT ? sizeof(ushort) : sizeof(encoded);
  const auto *bytes = reinterpret_cast<const uchar *>(&encoded);
  for (unsigned i = 0; i < width; ++i) target[i] = bytes[i];
  return true;
}

// Mirror G_ReadStruct: emit its fixed-size record first, then the variable
// records in table order. The caller clears process-local caches in its copy.
template <typename T, size_t N>
bool WriteWorldStruct(SegmentWriter &writer, const saveField_t (&fields)[N],
                      const T &live, T copy, const ScriptSaveIds &ids,
                      unsigned size = sizeof(T))
{
  const auto *source = reinterpret_cast<const uchar *>(&live);
  auto *target = reinterpret_cast<uchar *>(&copy);
  unsigned count = 0;
  while (count < N && fields[count].type != SF_NONE) {
    const auto &field = fields[count++];
    const unsigned width = field.type == SF_STRING || field.type == SF_THREAD ||
                           field.type == SF_MODELUSHORT ? 2 : 4;
    if (field.ofs < 0 || static_cast<unsigned>(field.ofs) > size ||
        width > size - field.ofs ||
        !EncodeWorldField(field, source + field.ofs, target + field.ofs, ids)) return false;
  }
  if (count == N || !writer.Write(target, size)) return false;
  for (unsigned index = 0; index < count; ++index) {
    const auto &field = fields[index];
    const uchar *value = source + field.ofs;
    switch (field.type) {
    case SF_STRING: {
      const auto id = WorldWord<ushort>(value);
      if (id && !WriteWorldString(writer, SL_ConvertToString(id), 1024)) return false;
      break;
    }
    case SF_SCRIPTFUNCTION:
      if (!Scr_WriteMigrationCodePosition(writer, WorldWord<uchar *>(value))) return false;
      break;
    case SF_TYPE_TAG_INFO: {
      const auto *tag = WorldWord<tagInfo_t *>(value);
      if (tag && !WriteWorldStruct(writer, tagInfoFields, *tag, *tag, ids)) return false;
      break;
    }
    case SF_TYPE_SCRIPTED: {
      const auto *anim = WorldWord<animscripted_t *>(value);
      if (anim && !WriteWorldStruct(writer, animscriptedFields, *anim, *anim, ids)) return false;
      break;
    }
    default:
      break;
    }
  }
  return true;
}

bool WriteEntityLinks(SegmentWriter &writer, unsigned first)
{
  if (!first) return true;
  const auto &links = g_path.pathLinkInfoArray;
  unsigned index = first;
  for (unsigned count = 0; count < WorldCount(links); ++count) {
    if (index == 0 || index >= WorldCount(links)) return false;
    const auto &link = links[index];
    if (link.from >= g_path.actualNodeCount || link.to >= g_path.actualNodeCount ||
        !link.prev || link.prev >= WorldCount(links) ||
        !link.next || link.next >= WorldCount(links) || !gameWorldMp.path.nodes) return false;
    const auto &node = gameWorldMp.path.nodes[link.from].constant;
    bool found = false;
    for (unsigned i = 0; node.Links && i < node.totalLinkCount; ++i) {
      if (node.Links[i].nodeNum == link.to) {
        found = true;
        break;
      }
    }
    if (!found) {
      Com_PrintError(0x33, "Migration cannot capture disconnected path link %u -> %u\n",
                     link.from, link.to);
      return false;
    }
    if (!writer.Write(&link, sizeof(link))) return false;
    index = link.next;
    if (index == first) return true;
  }
  return false;
}

bool WriteWorldEntity(SegmentWriter &writer, const gentity_t &entity, const ScriptSaveIds &ids)
{
  // The native entity table has no fixup for an active flame attacker.
  for (const auto &damage : entity.flame_timed_damage)
    if (damage.attacker) return false;
  gentity_t copy = entity;
  copy.nextFree = nullptr;
  copy.physObjId = entity.physObjId == -1 ? -1 : 0;
  copy.avoidHandle = 'a';
  // ReadActor supplies this pointer for actor entities.
  if (entity.actor) copy.field36_0x22c.actorInfo.scripted = nullptr;
  if (!WriteWorldStruct(writer, gentityFields, entity, copy, ids)) return false;
  const auto *extra = reinterpret_cast<const uchar *>(&entity.s.un2);
  if (entity.s.eType == 6 && !writer.Write(extra + 1, 3)) return false;
  if (entity.s.eType == 14 && !writer.Write(extra + 3, 3)) return false;
  return WriteEntityLinks(writer, entity.disconnectedLinks);
}

bool WriteWorldActor(SegmentWriter &writer, const actor_t &actor, const ScriptSaveIds &ids)
{
  const auto flags = WorldWord<unsigned>(reinterpret_cast<const uchar *>(&actor.flags));
  if (!writer.WriteInt32(flags)) return false;
  if (!(flags & 1)) return true;
  // These references have no fixup in the native actor table.
  if (actor.combat.pAttackScriptFunc) return false;
  for (const auto &suppressant : actor.Suppressant)
    if (suppressant.pSuppressor) return false;
  actor_t copy = actor;
  copy.Physics.m_gjkcc_input = nullptr;
  copy.Physics.proximity_data = {};
  copy.pszDebugInfo = nullptr;
  copy.anim.pPrevAnimScriptFunc = nullptr;
  // ReadActor clears the sensory cache on the receiving side.
  for (auto &info : copy.sentientInfo) info = {};
  for (auto &node : copy.nodeSelect.pPotentialCoverNode) node = nullptr;
  if (!WriteWorldStruct(writer, actorFields, actor, copy, ids, 0x26b0)) return false;
  if (actor.ent && !WriteWorldStruct(writer, actorEntFields, actor.ent->field36_0x22c.actorInfo,
                                    actor.ent->field36_0x22c.actorInfo, ids)) return false;
  const auto &nodes = actor.nodeSelect;
  if (nodes.iPotentialCoverNodeCount < 0 ||
      static_cast<unsigned>(nodes.iPotentialCoverNodeCount) > WorldCount(nodes.pPotentialCoverNode))
    return false;
  for (int i = 0; i < nodes.iPotentialCoverNodeCount; ++i) {
    unsigned node = 0;
    if (!WorldIndex(nodes.pPotentialCoverNode[i], gameWorldMp.path.nodes, g_path.actualNodeCount, node) ||
        !writer.WriteInt32(node)) return false;
  }
  return true;
}

bool WriteWorldClientInfo(SegmentWriter &writer, const clientInfo_t &info)
{
  const auto frame = [&](lerpFrame_t frame) {
    unsigned animation = 0;
    if (frame.animation && (!level_bgs.animData ||
        !WorldIndex(frame.animation, level_bgs.animData->animScriptData.animations,
                    level_bgs.animData->animScriptData.numAnimations, animation))) return false;
    static_assert(sizeof(frame) == 0x34 && sizeof(frame.animation) == 4);
    frame.animation = reinterpret_cast<animation_s *>(animation);
    return writer.Write(&frame, sizeof(frame));
  };
  return frame(info.legs) && frame(info.torso) &&
         writer.WriteInt32(info.stanceTransitionTime) && writer.WriteInt32(info.turnAnimEndTime) &&
         writer.WriteByte(info.turnAnimType) && writer.Write(info.clientConditions, sizeof(info.clientConditions));
}

bool WriteWorldVehicle(SegmentWriter &writer, const vehicle_t &vehicle, const ScriptSaveIds &ids)
{
  if (vehicle.entNum == 0x3ff || vehicle.entNum < 0) return writer.WriteInt32(0);
  if (static_cast<unsigned>(vehicle.entNum) >= WorldCount(g_entities) ||
      g_entities[vehicle.entNum].vehicle != &vehicle)
    return false;
  if (vehicle.defIndex < 0 || vehicle.defIndex >= bg_numVehicleDefs ||
      !bg_vehicleDefs[vehicle.defIndex]) return false;
  const char *name = bg_vehicleDefs[vehicle.defIndex]->name;
  if (!name || !*name) return false;
  unsigned length = 0;
  while (length <= 255 && name[length]) ++length;
  unsigned custom = 0, ai = 0;
  if (length > 255 ||
      !WorldIndex(vehicle.pathPos.customPath, gCustomPaths, WorldCount(gCustomPaths), custom) ||
      !WorldIndex(vehicle.pathPos.aiPath, gAIVehiclePaths, WorldCount(gAIVehiclePaths), ai)) return false;
  vehicle_t copy = vehicle;
  copy.pathPos.customPath = nullptr;
  copy.pathPos.aiPath = nullptr;
  copy.nitrousVehicle = nullptr;
  copy.vehicle_cache.proximity_data = {};
  // The Windows vehicle field table has no fixup for sentient or sight pointers.
  if (vehicle.sentient || vehicle.sight.faceLikelyEnemyPathNode) return false;
  for (const auto &target : vehicle.threat.secondaryTargets)
    if (target.node) return false;
  for (const auto &info : vehicle.sentientInfo)
    if (info.pLastKnownNode) return false;
  return writer.WriteInt32(1) && WriteWorldStruct(writer, vehicleFields, vehicle, copy, ids) &&
         writer.WriteByte(static_cast<uchar>(length)) && writer.Write(name, length) &&
         writer.WriteInt32(custom - 1) && writer.WriteInt32(ai - 1);
}

bool WriteWorldVehiclePaths(SegmentWriter &writer)
{
  for (unsigned i = 0; i < WorldCount(gAIVehiclePaths); ++i) {
    const auto &path = gAIVehiclePaths[i];
    if (path.owner != 0x3ff && (!writer.WriteInt32(i) || !writer.Write(&path, sizeof(path)))) return false;
  }
  if (!writer.WriteInt32(-1)) return false;
  for (unsigned i = 0; i < WorldCount(gCustomPaths); ++i) {
    const auto &path = gCustomPaths[i];
    if (path.inUse && (!writer.WriteInt32(i) || !writer.Write(&path, sizeof(path)))) return false;
  }
  if (num_heli_height_lock_patches < 0 ||
      static_cast<unsigned>(num_heli_height_lock_patches) > WorldCount(heli_height_lock_patches) ||
      !writer.WriteInt32(-1)) return false;
  for (int i = 0; i < num_heli_height_lock_patches; ++i) {
    const auto &patch = heli_height_lock_patches[i];
    if (!patch.enabled && !writer.WriteInt32(patch.brushmodel)) return false;
  }
  return writer.WriteInt32(-1);
}

bool WriteWorldDestructibles(SegmentWriter &writer)
{
  if (s_numDestructibles > WorldCount(s_destructibles) || !writer.WriteInt32(s_numDestructibles))
    return false;
  unsigned written = 0;
  for (unsigned i = 0; i < WorldCount(s_destructibles); ++i) {
    const auto &entry = s_destructibles[i];
    if (entry.entNum == 0x3ff) continue;
    if (entry.entNum < 0 || entry.entNum >= 0x3ff || entry.pieceCount < 0 ||
        (entry.pieceCount && !entry.pieceArray) || ++written > s_numDestructibles) return false;
    auto copy = entry;
    copy.ddef = nullptr;
    copy.pieceArray = nullptr;
    if (!writer.WriteInt32(i) || !writer.Write(&copy, sizeof(copy)) ||
        !writer.WriteInt32(entry.pieceCount)) return false;
    for (int piece = 0; piece < entry.pieceCount; ++piece) {
      auto saved = entry.pieceArray[piece];
      // Native load does not rebuild a donor's local XDoll handle.
      if (saved.xdollHandle || !writer.Write(&saved, sizeof(saved))) return false;
    }
  }
  return written == s_numDestructibles;
}

bool WriteWorldDvars(SegmentWriter &writer)
{
  ghidra_atomic_add(&g_dvarCritSect.readCount, 1L);
  while (g_dvarCritSect.writeCount != 0) Sleep(0);
  const bool ok = MigrationCheckpoint::WriteDvars(
      writer, s_dvarHashTable, WorldCount(s_dvarHashTable),
      [](dvar_t *dvar) { return Dvar_ValueToString(dvar, dvar->current); }, 0x400);
  ghidra_atomic_add(&g_dvarCritSect.readCount, -1L);
  return ok;
}

bool WriteWorldBot(SegmentWriter &writer, const client_t &client, const bot_t &bot)
{
  bot_t saved = bot;
  // Bot_Load restores the transient entity link to the receiving slot.
  saved.ent = nullptr;
  if (saved.failsafe) return false;
  for (const auto &goal : saved.goals)
    if (goal.node || goal.notify) return false;
  return WriteWorldString(writer, client.name, sizeof(client.name)) &&
         writer.Write(&saved, sizeof(saved));
}

} // namespace

bool G_CollectMigrationWorldSaveIds(ScriptSaveIds &ids)
{
  if (!level.actors || !svs.clients || level.maxclients < 1 || level.maxclients > 18)
    return false;
  for (int index = 0; index < level.maxclients; ++index) {
    const auto &client = svs.clients[index];
    if (client.header.state >= MigrationCheckpoint::ConnectedClientState &&
        !Scr_AddMigrationSaveRoot(ids, client.scriptId)) return false;
  }
  // The actor field table carries the only SF_THREAD entry in the world
  // records. It may reference an object outside the VM's regular roots.
  for (int index = 0; index < 32; ++index) {
    const auto &actor = level.actors[index];
    const auto *bytes = reinterpret_cast<const uchar *>(&actor);
    if (!(WorldWord<unsigned>(bytes) & 1)) continue;
    for (const auto &field : actorFields) {
      if (field.type == SF_NONE) break;
      if (field.type == SF_THREAD &&
          !Scr_AddMigrationSaveRoot(ids, WorldWord<ushort>(bytes + field.ofs))) return false;
    }
  }
  return true;
}

bool G_WriteMigrationWorldSegment(SegmentWriter &writer, const ScriptSaveIds &ids)
{
  static_assert(sizeof(gentity_t) == 0x31c && sizeof(gclient_t) == 0x5808 &&
                sizeof(sentient_t) == 0x8c && sizeof(TurretInfo) == 0x11c &&
                sizeof(vehicle_t) == 0x2260 && sizeof(bot_t) == 0x510 &&
                sizeof(PathLinkInfo) == 8 && sizeof(objective_t) == 0x30);
  if (!level.actors || !level.sentients || !level.vehicles || !level.turrets ||
      level.maxclients < 1 || level.maxclients > 18 || !level.clients ||
      !svs.clients || !writer.Begin() || !G_WriteMigrationLevelHeader(writer)) return false;

  const auto config = [](int index, char *value, int size) { SV_GetConfigstring(index, value, size); };
  if (!WriteWorldDvars(writer) ||
      !MigrationCheckpoint::WriteConfigStrings(writer, 0x3f1, 1, false, config) ||
      !MigrationCheckpoint::WriteConfigStrings(writer, 10, 1, false, config) ||
      !G_WriteMigrationPlayerCorpses(writer, g_scr_data.playerCorpseInfo)) return false;

  for (unsigned i = 0; i < WorldCount(g_entities); ++i) {
    const auto &entity = g_entities[i];
    if (entity.r.inuse && (!writer.WriteInt32(i) || !WriteWorldEntity(writer, entity, ids))) {
      Com_PrintError(0x33, "Migration cannot encode entity %u (type %d)\n", i, entity.s.eType);
      return false;
    }
  }
  if (!writer.WriteInt32(-1)) return false;
  for (int i = 0; i < 32; ++i) {
    if (!WriteWorldActor(writer, level.actors[i], ids)) return false;
  }
  for (int i = 0; i < 72; ++i) {
    const auto &sentient = level.sentients[i];
    if (!writer.WriteByte(sentient.inuse ? 1 : 0) ||
        (sentient.inuse && !WriteWorldStruct(writer, sentientFields, sentient, sentient, ids))) return false;
  }
  for (int i = 0; i < 16; ++i) {
    if (!WriteWorldVehicle(writer, level.vehicles[i], ids)) return false;
  }
  if (!WriteWorldVehiclePaths(writer)) return false;
  for (int i = 0; i < 32; ++i) {
    const auto &turret = level.turrets[i];
    if (!writer.WriteInt32(turret.inuse ? 1 : 0) ||
        (turret.inuse && !WriteWorldStruct(writer, turretFields, turret, turret, ids))) return false;
  }
  if (!G_WriteMigrationCorpses(writer, g_scr_data.actorCorpseInfo,
                              WorldCount(g_scr_data.actorCorpseInfo))) return false;
  if (!WriteWorldDestructibles(writer)) return false;
  for (unsigned i = 0; i < WorldCount(level.objectives); ++i) {
    const auto &objective = level.objectives[i];
    if (objective.state && (!writer.WriteInt32(i) || !writer.Write(&objective, sizeof(objective))))
      return false;
  }
  if (!writer.WriteInt32(-1)) return false;
  for (int i = 0; i < level.maxclients; ++i) {
    const auto &client = svs.clients[i];
    if (client.header.state >= MigrationCheckpoint::ConnectedClientState && client.bIsTestClient &&
        (!level.bots || !WriteWorldBot(writer, client, level.bots[i]))) return false;
  }
  for (int i = 0; i < level.maxclients; ++i) {
    const auto &client = level.clients[i];
    if (client.sess.connected == CON_DISCONNECTED) continue;
    auto copy = client;
    copy.sess.scriptPersId = 0; // Read from the server client record.
    if (!writer.WriteInt32(i) || !WriteWorldStruct(writer, gclientFields, client, copy, ids) ||
        !WriteWorldClientInfo(writer, level_bgs.clientinfo[i])) return false;
  }
  return writer.WriteInt32(-1) && writer.End();
}

namespace {
using MigrationCheckpoint::LocalSegmentReader;

bool ReadWorldText(LocalSegmentReader &reader, unsigned capacity, bool &empty)
{
  for (unsigned i = 0; i < capacity; ++i) {
    uchar c;
    if (!reader.Read(&c, 1)) return false;
    if (!c) { empty = !i; return true; }
  }
  return false;
}

bool CheckWorldStruct(LocalSegmentReader &reader, const saveField_t *fields, unsigned fieldCount,
                      uchar *record, unsigned size, unsigned slots, unsigned depth)
{
  if (depth > 2 || !reader.Read(record, size)) return false;
  for (unsigned i = 0; i < fieldCount; ++i) {
    const auto &field = fields[i];
    if (field.type == SF_NONE) return true;
    const bool narrow = field.type == SF_STRING || field.type == SF_THREAD || field.type == SF_MODELUSHORT;
    const unsigned width = narrow ? 2 : 4;
    if (field.ofs < 0 || static_cast<unsigned>(field.ofs) > size || width > size - field.ofs) return false;
    const uchar *at = record + field.ofs;
    const unsigned value = narrow ? WorldWord<ushort>(at) : WorldWord<unsigned>(at);
    unsigned limit;
    bool empty;
    switch (field.type) {
      case SF_STRING:
        if (value > 1 || (value && !ReadWorldText(reader, 1024, empty))) return false;
        continue;
      case SF_ENTITY: case SF_ENTHANDLE: limit = WorldCount(g_entities); break;
      case SF_CLIENT: limit = slots; break;
      case SF_ACTOR: case SF_TURRETINFO: limit = 32; break;
      case SF_SENTIENT: case SF_SENTIENTHANDLE: limit = 72; break;
      case SF_VEHICLE: limit = 16; break;
      case SF_DESTRUCTIBLE: limit = WorldCount(s_destructibles); break;
      case SF_THREAD: limit = MigrationCheckpoint::ScriptObjectCapacity - 1; break;
      case SF_PATHNODE: limit = MigrationCheckpoint::StaticPathNodeLimit; break;
      case SF_MODELINT: case SF_MODELUSHORT: limit = WorldCount(level.modelMap) - 1; break;
      case SF_ANIMSCRIPT:
        if (value == 0xffffffffu) continue;
        limit = (sizeof(g_scr_data) - 4332 - sizeof(scr_animscript_t)) / sizeof(scr_animscript_t);
        break;
      case SF_ANIMTREE:
        if (value == 0xffffffffu) continue;
        limit = WorldCount(gScrAnimPub[0].xanim_lookup[1]) - 1;
        break;
      case SF_TYPE_TAG_INFO: case SF_TYPE_SCRIPTED: {
        if (value > 1) return false;
        if (!value) continue;
        uchar nested[0x80];
        const bool tag = field.type == SF_TYPE_TAG_INFO;
        if (!CheckWorldStruct(reader, tag ? tagInfoFields : animscriptedFields,
            tag ? WorldCount(tagInfoFields) : WorldCount(animscriptedFields),
            nested, tag ? 0x74 : 0x80, slots, depth + 1)) return false;
        continue;
      }
      case SF_SCRIPTFUNCTION: {
        bool noFile, noName;
        unsigned checksum, offset;
        if (value || !ReadWorldText(reader, 64, noFile) || !ReadWorldText(reader, 64, noName) ||
            !reader.ReadInt32(checksum) || !reader.ReadInt32(offset)) return false;
        if (offset == 0xffffffffu ? (!noFile || !noName || checksum) :
                                   (noFile || noName || offset > 0x7fffffffu)) return false;
        continue;
      }
      default: return false;
    }
    if (value > limit) return false;
  }
  return false;
}
}

bool G_ValidateMigrationCorpseInfo(const clientInfo_t &info, unsigned animationLimit);

static bool CheckMigrationWorldEntities(LocalSegmentReader &reader, unsigned slots)
{
  constexpr unsigned animations = sizeof(bgsAnim_s::animScriptData.animations) / sizeof(animation_s);
  for (unsigned corpse = 0; corpse < WorldCount(g_scr_data.playerCorpseInfo); ++corpse) {
    unsigned ent, time;
    if (!reader.ReadInt32(ent)) return false;
    if (ent == 0xffffffffu) continue;
    clientInfo_t info;
    uchar falling;
    if (ent >= WorldCount(g_entities) || !reader.ReadInt32(time) || !reader.Read(&info, sizeof(info)) ||
        !reader.Read(&falling, 1) || falling > 1 || !G_ValidateMigrationCorpseInfo(info, animations)) return false;
  }
  unsigned nextIndex = 0;
  for (;;) {
    unsigned index;
    if (!reader.ReadInt32(index)) return false;
    if (index == 0xffffffffu) break;
    if (index < nextIndex || index >= WorldCount(g_entities)) return false;
    nextIndex = index + 1;
    gentity_t entity = {};
    if (!CheckWorldStruct(reader, gentityFields, WorldCount(gentityFields),
                          reinterpret_cast<uchar *>(&entity), sizeof(entity), slots, 0) ||
        entity.s.number != index || entity.handler >= WorldCount(entityHandlers) || !entity.r.inuse ||
        entity.nextFree || (entity.physObjId != -1 && entity.physObjId != 0)) return false;
    for (const auto &damage : entity.flame_timed_damage) if (damage.attacker) return false;
    if ((entity.s.eType == 6 || entity.s.eType == 14) &&
        !MigrationCheckpoint::ConsumeCheckpointBytes(reader, 3)) return false;
    if (!entity.disconnectedLinks) continue;
    constexpr unsigned linkCount = sizeof(g_path.pathLinkInfoArray) / sizeof(g_path.pathLinkInfoArray[0]);
    bool seen[linkCount] = {};
    unsigned link = entity.disconnectedLinks;
    do {
      PathLinkInfo record;
      if (!link || link >= linkCount || seen[link] || !reader.Read(&record, sizeof(record)) ||
          !record.prev || record.prev >= linkCount || record.from >= MigrationCheckpoint::StaticPathNodeLimit ||
          record.to >= MigrationCheckpoint::StaticPathNodeLimit) return false;
      seen[link] = true;
      link = record.next;
    } while (link != entity.disconnectedLinks);
  }
  for (unsigned seat = 0; seat < 32; ++seat) {
    unsigned flags;
    if (!reader.ReadInt32(flags)) return false;
    if (!(flags & 1)) continue;
    actor_t actor = {};
    if (!CheckWorldStruct(reader, actorFields, WorldCount(actorFields),
                          reinterpret_cast<uchar *>(&actor), 0x26b0, slots, 0) ||
        WorldWord<unsigned>(reinterpret_cast<const uchar *>(&actor.flags)) != flags ||
        actor.Physics.m_gjkcc_input || actor.pszDebugInfo || actor.anim.pPrevAnimScriptFunc ||
        actor.combat.pAttackScriptFunc) return false;
    for (const auto &entry : actor.Suppressant) if (entry.pSuppressor) return false;
    if (actor.ent) {
      uchar entFields[8];
      if (!CheckWorldStruct(reader, actorEntFields, WorldCount(actorEntFields),
                            entFields, sizeof(entFields), slots, 0)) return false;
    }
    const auto &nodes = actor.nodeSelect;
    if (!MigrationCheckpoint::ValidWorldListCount(nodes.iPotentialCoverNodeCount,
                                                  WorldCount(nodes.pPotentialCoverNode))) return false;
    for (const auto &node : nodes.pPotentialCoverNode) if (node) return false;
    for (int i = 0; i < nodes.iPotentialCoverNodeCount; ++i) {
      unsigned node;
      if (!reader.ReadInt32(node) || node > MigrationCheckpoint::StaticPathNodeLimit) return false;
    }
  }
  for (unsigned seat = 0; seat < 72; ++seat) {
    uchar present;
    if (!reader.Read(&present, 1) || present > 1) return false;
    if (!present) continue;
    uchar record[sizeof(sentient_t)];
    if (!CheckWorldStruct(reader, sentientFields, WorldCount(sentientFields),
                          record, sizeof(record), slots, 0) ||
        record[__builtin_offsetof(sentient_t, inuse)] != 1) return false;
  }
  return true;
}
