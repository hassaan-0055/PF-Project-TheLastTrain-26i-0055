#include "switches.h"
#include "physics.h"
#include "util.h"

// Door lock mechanics, lifts, and cabinet verification without structures

// Lift 1 runs unconditionally between Floor 1 and Floor 2.
bool canUseLift1(int fromFloor, int toFloor) {
    bool fromOk = (fromFloor == 1 || fromFloor == 2);
    bool toOk = (toFloor == 1 || toFloor == 2);
    return fromOk && toOk && fromFloor != toFloor;
}

static bool isLift2Floor(int floor) {
    return floor == 2 || floor == 4 || floor == 5;
}

// Lift 2 stops at Floors 2, 4, 5. It needs repair (fuse + pass) or an emergency trip.
bool canUseLift2(int fromFloor, int toFloor, bool lift2Operational, int emergencyTripsLeft) {
    if (!isLift2Floor(fromFloor) || !isLift2Floor(toFloor) || fromFloor == toFloor) return false;
    return lift2Operational || emergencyTripsLeft > 0;
}

bool unlockFloor3Door(const char inventory[MAX_INVENTORY_CAPACITY], int inventoryCount) {
    return hasItem(inventory, inventoryCount, ENT_MASTER_KEY);
}

// Consumes the Fuse from inventory and marks it installed in the Control Panel.
bool installFuseControlPanel(char inventory[MAX_INVENTORY_CAPACITY], int& inventoryCount,
                             bool objectives[NUM_OBJECTIVES], int& score) {
    if (objectives[OBJ_FUSE_INSTALLED]) return false;
    if (!removeItem(inventory, inventoryCount, ENT_FUSE)) return false;
    objectives[OBJ_FUSE_INSTALLED] = true;
    applyScoreDelta(score, SCORE_INSTALL_FUSE);
    return true;
}

// The code is only accepted once all three clue digits were discovered.
bool verifyCabinetCode(const char* enteredCode, const bool objectives[NUM_OBJECTIVES]) {
    bool allClues = objectives[OBJ_CLUE_4] && objectives[OBJ_CLUE_2] && objectives[OBJ_CLUE_7];
    return allClues && stringEquals(enteredCode, "427");
}
