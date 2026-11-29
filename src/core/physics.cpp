#include "physics.h"
#include "switches.h"
#include "util.h"

// Movement validation and resource adjustments without structures

// Staircases as parallel arrays: {floorA, roomA, floorB, roomB}
static const int NUM_STAIRS = 3;
static const int STAIRS[NUM_STAIRS][4] = {
    {1, 1, 2, 1},   // S1
    {2, 1, 3, 1},   // S2
    {4, 1, 5, 1}    // S3
};

static bool inBounds(int floor, int room) {
    return floor >= 1 && floor <= NUM_FLOORS && room >= 1 && room <= ROOMS_PER_FLOOR;
}

// Returns true when a passage exists; outConnType tells which kind (D, W, L, S, 1, 2).
// A wall or a missing link returns false (outConnType = '#' for a wall).
bool isDirectlyConnected(int fromF, int fromR, int toF, int toR,
                         const char horizontalConn[NUM_FLOORS][ROOMS_PER_FLOOR - 1],
                         char& outConnType) {
    outConnType = CONN_NONE;
    if (!inBounds(fromF, fromR) || !inBounds(toF, toR)) return false;
    if (fromF == toF && fromR == toR) return false;

    // Same floor, neighbouring rooms: read the parsed connector between them.
    if (fromF == toF && (fromR - toR == 1 || toR - fromR == 1)) {
        int left = (fromR < toR ? fromR : toR) - 1;
        outConnType = horizontalConn[fromF - 1][left];
        return outConnType == CONN_DOOR || outConnType == CONN_WINDOW ||
               outConnType == CONN_LOCKED_DOOR;
    }

    for (int i = 0; i < NUM_STAIRS; i++) {
        bool forward = STAIRS[i][0] == fromF && STAIRS[i][1] == fromR &&
                       STAIRS[i][2] == toF && STAIRS[i][3] == toR;
        bool backward = STAIRS[i][2] == fromF && STAIRS[i][3] == fromR &&
                        STAIRS[i][0] == toF && STAIRS[i][1] == toR;
        if (forward || backward) {
            outConnType = CONN_STAIRS;
            return true;
        }
    }

    // Lift 1 shaft sits between R2 and R3 on Floors 1 and 2.
    bool lift1Rooms = (fromR == 2 || fromR == 3) && (toR == 2 || toR == 3);
    if (lift1Rooms && canUseLift1(fromF, toF)) {
        outConnType = CONN_LIFT1;
        return true;
    }

    // Lift 2 shaft serves R4 on Floors 2, 4, 5 (access is checked separately).
    if (fromR == 4 && toR == 4 && canUseLift2(fromF, toF, true, 0)) {
        outConnType = CONN_LIFT2;
        return true;
    }
    return false;
}

bool canTraverse(int targetFloor, int targetRoom, char connType,
                 const char inventory[MAX_INVENTORY_CAPACITY], int inventoryCount,
                 int emergencyTripsLeft, bool lift2Operational) {
    if (!inBounds(targetFloor, targetRoom)) return false;
    switch (connType) {
        case CONN_DOOR:
        case CONN_WINDOW:
        case CONN_STAIRS:
        case CONN_LIFT1:
            return true;
        case CONN_LOCKED_DOOR:
            return unlockFloor3Door(inventory, inventoryCount);
        case CONN_LIFT2:
            return lift2Operational || emergencyTripsLeft > 0;
        default:
            return false;
    }
}

void applyResourceDelta(int& energy, int& time, int deltaEnergy, int deltaTime) {
    energy = clampInt(energy + deltaEnergy, 0, MAX_ENERGY);
    time = clampInt(time + deltaTime, 0, MAX_TIME);
}

void applyScoreDelta(int& score, int deltaScore) {
    score = clampInt(score + deltaScore, 0, SCORE_MAXIMUM);
}

bool hasItem(const char inventory[MAX_INVENTORY_CAPACITY], int inventoryCount, char itemSymbol) {
    for (int i = 0; i < inventoryCount && i < MAX_INVENTORY_CAPACITY; i++) {
        if (inventory[i] == itemSymbol) return true;
    }
    return false;
}

bool addItem(char inventory[MAX_INVENTORY_CAPACITY], int& inventoryCount, char itemSymbol) {
    if (inventoryCount < 0 || inventoryCount >= MAX_INVENTORY_CAPACITY) return false;
    inventory[inventoryCount] = itemSymbol;
    inventoryCount++;
    return true;
}

// Removes the first matching item and shifts the rest left to keep the array packed.
bool removeItem(char inventory[MAX_INVENTORY_CAPACITY], int& inventoryCount, char itemSymbol) {
    for (int i = 0; i < inventoryCount && i < MAX_INVENTORY_CAPACITY; i++) {
        if (inventory[i] == itemSymbol) {
            for (int j = i; j < inventoryCount - 1; j++) inventory[j] = inventory[j + 1];
            inventoryCount--;
            inventory[inventoryCount] = ENT_NONE;
            return true;
        }
    }
    return false;
}
