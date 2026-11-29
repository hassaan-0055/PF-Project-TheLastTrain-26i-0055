#include "logger.h"
#include "level.h"
#include "util.h"
#include <cstdio>

// File persistence for savegame.txt and game_summary.txt using primitive variables

static const char* SAVE_MAGIC = "THE_LAST_TRAIN_SAVE_V1";

bool saveGameStateToFile(const char* filename,
                         int playerFloor, int playerRoom,
                         int energy, int time, int score,
                         const char inventory[MAX_INVENTORY_CAPACITY], int inventoryCount,
                         const bool objectives[NUM_OBJECTIVES], int emergencyTripsLeft,
                         const char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                         const int entityCounts[NUM_FLOORS][ROOMS_PER_FLOOR]) {
    FILE* fp = fopen(filename, "w");
    if (fp == nullptr) return false;

    fprintf(fp, "%s\n", SAVE_MAGIC);
    fprintf(fp, "PLAYER_ROOM F%d-R%d\n", playerFloor, playerRoom);
    fprintf(fp, "ENERGY %d\n", energy);
    fprintf(fp, "TIME %d\n", time);
    fprintf(fp, "SCORE %d\n", score);
    fprintf(fp, "EMERGENCY_TRIPS %d\n", emergencyTripsLeft);
    fprintf(fp, "INVENTORY %d", inventoryCount);
    for (int i = 0; i < inventoryCount && i < MAX_INVENTORY_CAPACITY; i++) fprintf(fp, " %c", inventory[i]);
    fprintf(fp, "\nOBJECTIVES %d", NUM_OBJECTIVES);
    for (int i = 0; i < NUM_OBJECTIVES; i++) fprintf(fp, " %d", objectives[i] ? 1 : 0);
    fprintf(fp, "\n");
    for (int f = 0; f < NUM_FLOORS; f++) {
        for (int r = 0; r < ROOMS_PER_FLOOR; r++) {
            fprintf(fp, "ROOM F%d-R%d %d", f + 1, r + 1, entityCounts[f][r]);
            for (int e = 0; e < entityCounts[f][r] && e < MAX_ENTITIES_PER_ROOM; e++) {
                fprintf(fp, " %c", roomEntities[f][r][e]);
            }
            fprintf(fp, "\n");
        }
    }
    fprintf(fp, "END\n");
    fclose(fp);
    return true;
}

// Reads "<KEY> <int>" and checks the key matches.
static bool readKeyInt(FILE* fp, const char* expectedKey, int& value) {
    char key[MAX_NAME_LEN];
    if (fscanf(fp, "%31s %d", key, &value) != 2) return false;
    return stringEquals(key, expectedKey);
}

// Everything is parsed into temporaries first; the live state is only
// overwritten when the whole file is valid, so a bad save cannot corrupt a game.
bool loadGameStateFromFile(const char* filename,
                           int& playerFloor, int& playerRoom,
                           int& energy, int& time, int& score,
                           char inventory[MAX_INVENTORY_CAPACITY], int& inventoryCount,
                           bool objectives[NUM_OBJECTIVES], int& emergencyTripsLeft,
                           char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                           int entityCounts[NUM_FLOORS][ROOMS_PER_FLOOR]) {
    FILE* fp = fopen(filename, "r");
    if (fp == nullptr) return false;

    bool ok = true;
    char word[MAX_NAME_LEN];
    char roomId[MAX_NAME_LEN];
    int f = 0, r = 0, e = 0, t = 0, s = 0, trips = 0, invCount = 0, objCount = 0;
    char inv[MAX_INVENTORY_CAPACITY];
    bool objs[NUM_OBJECTIVES];
    char ents[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM];
    int counts[NUM_FLOORS][ROOMS_PER_FLOOR];

    ok = ok && fscanf(fp, "%31s", word) == 1 && stringEquals(word, SAVE_MAGIC);
    ok = ok && fscanf(fp, "%31s %31s", word, roomId) == 2 && stringEquals(word, "PLAYER_ROOM") &&
         parseRoomId(roomId, f, r);
    ok = ok && readKeyInt(fp, "ENERGY", e) && e >= 0 && e <= MAX_ENERGY;
    ok = ok && readKeyInt(fp, "TIME", t) && t >= 0 && t <= MAX_TIME;
    ok = ok && readKeyInt(fp, "SCORE", s) && s >= 0 && s <= SCORE_MAXIMUM;
    ok = ok && readKeyInt(fp, "EMERGENCY_TRIPS", trips) && trips >= 0 && trips <= EMERGENCY_TRIPS_PER_CARD;
    ok = ok && readKeyInt(fp, "INVENTORY", invCount) && invCount >= 0 && invCount <= MAX_INVENTORY_CAPACITY;
    for (int i = 0; ok && i < invCount; i++) ok = fscanf(fp, " %c", &inv[i]) == 1 && isEntitySymbol(inv[i]);
    ok = ok && readKeyInt(fp, "OBJECTIVES", objCount) && objCount == NUM_OBJECTIVES;
    for (int i = 0; ok && i < NUM_OBJECTIVES; i++) {
        int flag = 0;
        ok = fscanf(fp, "%d", &flag) == 1 && (flag == 0 || flag == 1);
        objs[i] = (flag == 1);
    }
    for (int fi = 0; ok && fi < NUM_FLOORS; fi++) {
        for (int ri = 0; ok && ri < ROOMS_PER_FLOOR; ri++) {
            int rf = 0, rr = 0, n = 0;
            ok = fscanf(fp, "%31s %31s %d", word, roomId, &n) == 3 && stringEquals(word, "ROOM") &&
                 parseRoomId(roomId, rf, rr) && rf == fi + 1 && rr == ri + 1 &&
                 n >= 0 && n <= MAX_ENTITIES_PER_ROOM;
            counts[fi][ri] = n;
            for (int k = 0; k < MAX_ENTITIES_PER_ROOM; k++) ents[fi][ri][k] = ENT_NONE;
            for (int k = 0; ok && k < n; k++) ok = fscanf(fp, " %c", &ents[fi][ri][k]) == 1 && isEntitySymbol(ents[fi][ri][k]);
        }
    }
    ok = ok && fscanf(fp, "%31s", word) == 1 && stringEquals(word, "END");
    fclose(fp);
    if (!ok) return false;

    playerFloor = f;
    playerRoom = r;
    energy = e;
    time = t;
    score = s;
    emergencyTripsLeft = trips;
    inventoryCount = invCount;
    for (int i = 0; i < MAX_INVENTORY_CAPACITY; i++) inventory[i] = (i < invCount) ? inv[i] : ENT_NONE;
    for (int i = 0; i < NUM_OBJECTIVES; i++) objectives[i] = objs[i];
    for (int fi = 0; fi < NUM_FLOORS; fi++) {
        for (int ri = 0; ri < ROOMS_PER_FLOOR; ri++) {
            entityCounts[fi][ri] = counts[fi][ri];
            for (int k = 0; k < MAX_ENTITIES_PER_ROOM; k++) roomEntities[fi][ri][k] = ents[fi][ri][k];
        }
    }
    return true;
}

bool resetAuditLog(const char* filename) {
    FILE* fp = fopen(filename, "w");
    if (fp == nullptr) return false;
    fclose(fp);
    return true;
}

bool appendAuditEntry(const char* filename, int floor, int room, const char* command,
                      bool accepted, int energy, int time, int score) {
    FILE* fp = fopen(filename, "a");
    if (fp == nullptr) return false;
    fprintf(fp, "[F%d-R%d] %-22s %-8s E=%3d T=%3d S=%3d\n", floor, room,
            command ? command : "", accepted ? "OK" : "REJECTED", energy, time, score);
    fclose(fp);
    return true;
}

void writeGameSummaryReport(const char* filename,
                            int score, int remainingEnergy, int remainingTime,
                            const bool objectives[NUM_OBJECTIVES], bool victory) {
    FILE* fp = fopen(filename, "w");
    if (fp == nullptr) {
        printf("Warning: could not write %s\n", filename);
        return;
    }
    fprintf(fp, "THE LAST TRAIN - FINAL SESSION REPORT\n");
    fprintf(fp, "=====================================\n");
    fprintf(fp, "RESULT           : %s\n", victory ? "VICTORY" : "DEFEAT");
    if (!victory) {
        const char* reason = "Session ended before the train departed";
        if (remainingEnergy <= 0) reason = "Energy depleted";
        else if (remainingTime <= 0) reason = "Time depleted";
        fprintf(fp, "REASON           : %s\n", reason);
    }
    fprintf(fp, "FINAL SCORE      : %d / %d\n", score, SCORE_MAXIMUM);
    fprintf(fp, "REMAINING ENERGY : %d / %d\n", remainingEnergy, MAX_ENERGY);
    fprintf(fp, "REMAINING TIME   : %d / %d\n", remainingTime, MAX_TIME);
    fprintf(fp, "\nOBJECTIVE CHECKLIST\n");
    for (int i = 0; i < OBJ_MISSION_WON; i++) {
        fprintf(fp, "  [%c] %s\n", objectives[i] ? 'X' : ' ', getObjectiveLabel(i));
    }

    fprintf(fp, "\nSESSION AUDIT (room, command, result, resources after)\n");
    FILE* audit = fopen(PATH_AUDIT, "r");
    if (audit != nullptr) {
        char line[MAX_LINE_LEN];
        while (fgets(line, MAX_LINE_LEN, audit) != nullptr) fputs(line, fp);
        fclose(audit);
    } else {
        fprintf(fp, "  (audit log unavailable)\n");
    }
    fclose(fp);
}
