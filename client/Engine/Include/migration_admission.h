#pragma once

namespace MigrationCheckpoint {
constexpr unsigned ServerSlotCountPad = 4;
constexpr unsigned AdmissionCapacityPad = 5;
}

// Active listen-server limits from a locally restored checkpoint. Zero
// clears the override on server teardown. Allocated memory is independent.
void G_SetMigrationAdmissionLimits(int slots, int players);
int G_MigrationEligibleSlots(int allocated);
int G_MigrationAdmissionCapacity();
int G_MigrationListingOccupancy();
