#include "viewer_iface.h"
#include "level.h"
#include "util.h"
#include <cstdio>
#include <cstring>

// Terminal UI and dashboard rendering using primitive parameters

static void printBar(int value, int maxValue) {
    const int width = 20;
    int filled = (maxValue > 0) ? (value * width) / maxValue : 0;
    filled = clampInt(filled, 0, width);
    printf("[");
    for (int i = 0; i < width; i++) printf("%c", i < filled ? '#' : '-');
    printf("] %3d/%d", value, maxValue);
}

void renderDashboard(int playerFloor, int playerRoom, int energy, int time, int score,
                     const char inventory[MAX_INVENTORY_CAPACITY], int inventoryCount,
                     int emergencyTripsLeft) {
    printf("+------------------------------------------------------+\n");
    printf(" Location : F%d-R%d (%s)\n", playerFloor, playerRoom, getRoomName(playerFloor, playerRoom));
    printf(" Energy   : ");
    printBar(energy, MAX_ENERGY);
    printf("\n Time     : ");
    printBar(time, MAX_TIME);
    printf("\n Score    : %d / %d\n", score, SCORE_MAXIMUM);
    printf(" Inventory: ");
    if (inventoryCount == 0) printf("(empty)");
    for (int i = 0; i < inventoryCount && i < MAX_INVENTORY_CAPACITY; i++) {
        printf("%s%c %s", i > 0 ? ", " : "", inventory[i], getEntityName(inventory[i]));
    }
    printf("\n Lift 2 emergency trips left: %d\n", emergencyTripsLeft);
    printf("+------------------------------------------------------+\n");
}

void renderRoomDetails(int floor, int room,
                       const char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                       int entityCount) {
    if (floor < 1 || floor > NUM_FLOORS || room < 1 || room > ROOMS_PER_FLOOR) return;
    printf(" Room F%d-R%d: %s\n", floor, room, getRoomName(floor, room));
    printf(" You see  : ");
    int count = clampInt(entityCount, 0, MAX_ENTITIES_PER_ROOM);
    if (count == 0) printf("nothing of interest");
    for (int i = 0; i < count; i++) {
        char c = roomEntities[floor - 1][room - 1][i];
        printf("%s%c %s", i > 0 ? ", " : "", c, getEntityName(c));
    }
    printf("\n");
}

// Re-reads the ASCII blueprint and marks the player's room with 'P'.
void renderAsciiBuilding(int playerFloor, int playerRoom) {
    FILE* fp = fopen(PATH_BUILDING, "r");
    if (fp == nullptr) {
        printf("(map unavailable: cannot open %s)\n", PATH_BUILDING);
        return;
    }
    char id[8];
    snprintf(id, sizeof(id), "F%d-R%d", playerFloor, playerRoom);

    char* line = new char[MAX_LINE_LEN];
    int lineNo = 0;
    while (fgets(line, MAX_LINE_LEN, fp) != nullptr) {
        lineNo++;
        char copy[MAX_LINE_LEN];
        strncpy(copy, line, MAX_LINE_LEN - 1);
        copy[MAX_LINE_LEN - 1] = '\0';
        trimWhitespace(copy);
        if (lineNo > 1 && copy[0] == '\0') break;   // blueprint ends at the first blank line

        char* pos = strstr(line, id);
        if (pos != nullptr && (int)strlen(pos) > 8 && pos[7] == ' ') pos[7] = 'P';
        printf("%s", line);
        if (line[strlen(line) - 1] != '\n') printf("\n");
    }
    printf(" P = You are here\n");
    delete[] line;
    fclose(fp);
}

void renderObjectivesChecklist(const bool objectives[NUM_OBJECTIVES]) {
    printHeader("OBJECTIVES");
    for (int i = 0; i < OBJ_MISSION_WON; i++) {
        printf("  [%c] %s\n", objectives[i] ? 'X' : ' ', getObjectiveLabel(i));
    }
}
