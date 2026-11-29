#include "level.h"
#include "physics.h"
#include "util.h"
#include <cstdio>
#include <cstring>

// Modular implementation using primitive arrays for map parsing and verification

static const char* ROOM_NAMES[NUM_FLOORS][ROOMS_PER_FLOOR] = {
    {"Entrance Lobby", "Reception", "Waiting Area", "Utility Room"},
    {"Lounge", "Archive", "Lab", "Meeting Room"},
    {"Stairwell Annex", "Security Vestibule", "Animal Room", "Control Room"},
    {"First Aid Station", "Medical Room", "Maintenance Corridor", "Office"},
    {"Security Room", "Train Boarding Platform", "Storage Room", "Observation Deck"}
};

static const char* OBJECTIVE_LABELS[NUM_OBJECTIVES] = {
    "Master Key collected", "Clue digit 4 found", "Clue digit 2 found", "Clue digit 7 found",
    "Cabinet unlocked (427)", "Train Key acquired", "Fuse collected", "Fuse installed at panel",
    "Lift Pass collected", "Lift 2 operational", "Passenger rescued", "Cat Carrier collected",
    "Cat secured", "Train prepared & boarded", "Mission won", "Mission failed"
};

const char* getRoomName(int floor, int room) {
    if (floor < 1 || floor > NUM_FLOORS || room < 1 || room > ROOMS_PER_FLOOR) return "Unknown";
    return ROOM_NAMES[floor - 1][room - 1];
}

const char* getObjectiveLabel(int objectiveIndex) {
    if (objectiveIndex < 0 || objectiveIndex >= NUM_OBJECTIVES) return "Unknown";
    return OBJECTIVE_LABELS[objectiveIndex];
}

const char* getEntityName(char entitySymbol) {
    switch (entitySymbol) {
        case ENT_MASTER_KEY:        return "Master Key";
        case ENT_ENERGY_PACK:       return "Energy Pack";
        case ENT_EMERGENCY_TOOLKIT: return "Emergency Toolkit";
        case ENT_CLUE_4:            return "Clue Digit 4";
        case ENT_FUSE:              return "Fuse";
        case ENT_CAT:               return "Cat";
        case ENT_CONTROL_PANEL:     return "Control Panel";
        case ENT_LIFT_PASS:         return "Lift Pass";
        case ENT_PASSENGER:         return "Injured Passenger";
        case ENT_MEDICAL_KIT:       return "Medical Kit";
        case ENT_EMERGENCY_CARD:    return "Emergency Access Card";
        case ENT_CLUE_2:            return "Clue Digit 2";
        case ENT_CLUE_7:            return "Clue Digit 7";
        case ENT_CABINET_TRAIN_KEY: return "Cabinet / Train Key";
        case ENT_CAT_CARRIER:       return "Cat Carrier";
        case ENT_OBSERVATION_TOKEN: return "Observation Token";
        default:                    return "Unknown";
    }
}

bool isEntitySymbol(char entitySymbol) {
    return entitySymbol != ENT_NONE && !stringEquals(getEntityName(entitySymbol), "Unknown");
}

// A floor header line contains "F<f>-R1" ... "F<f>-R4" left to right.
// Returns the floor number (1..5) and fills each room label's column, or 0 if not a header.
static int findFloorHeader(const char* line, int startCols[ROOMS_PER_FLOOR]) {
    for (int f = 1; f <= NUM_FLOORS; f++) {
        int found = 0;
        for (int r = 1; r <= ROOMS_PER_FLOOR; r++) {
            char id[8];
            snprintf(id, sizeof(id), "F%d-R%d", f, r);
            const char* pos = strstr(line, id);
            if (pos == nullptr) break;
            startCols[r - 1] = (int)(pos - line);
            if (r > 1 && startCols[r - 1] <= startCols[r - 2]) break;
            found++;
        }
        if (found == ROOMS_PER_FLOOR) return f;
    }
    return 0;
}

// Reads the token between two room labels: a single D/W/L/# is a connector,
// anything else (blank or "L1" lift shaft) means no horizontal passage.
static void parseConnectors(const char* header, const int startCols[ROOMS_PER_FLOOR],
                            char floorConn[ROOMS_PER_FLOOR - 1]) {
    for (int i = 0; i < ROOMS_PER_FLOOR - 1; i++) {
        char token[4] = {0};
        int len = 0;
        for (int col = startCols[i] + 5; col < startCols[i + 1]; col++) {
            if (header[col] != ' ' && len < 3) token[len++] = header[col];
        }
        bool single = (len == 1);
        char c = token[0];
        if (single && (c == CONN_DOOR || c == CONN_WINDOW || c == CONN_LOCKED_DOOR || c == CONN_SOLID_WALL)) {
            floorConn[i] = c;
        } else {
            floorConn[i] = CONN_NONE;
        }
    }
}

// Scans the line under the header: each room owns the columns between its walls.
static void parseEntities(const char* header, const char* row, const int startCols[ROOMS_PER_FLOOR],
                          char floorEntities[ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                          int floorCounts[ROOMS_PER_FLOOR]) {
    int rowLen = (int)strlen(row);
    const char* outerWall = strchr(header + startCols[ROOMS_PER_FLOOR - 1], '|');
    int lastEnd = outerWall ? (int)(outerWall - header) : (int)strlen(header);

    for (int i = 0; i < ROOMS_PER_FLOOR; i++) {
        int begin = startCols[i] - 1;
        int end = (i < ROOMS_PER_FLOOR - 1) ? startCols[i + 1] - 1 : lastEnd;
        if (begin < 0) begin = 0;
        for (int col = begin; col < end && col < rowLen; col++) {
            char c = row[col];
            if (!isEntitySymbol(c)) continue;
            if (floorCounts[i] >= MAX_ENTITIES_PER_ROOM) continue;
            floorEntities[i][floorCounts[i]] = c;
            floorCounts[i]++;
        }
    }
}

bool loadBuildingMap(const char* filename,
                     char horizontalConn[NUM_FLOORS][ROOMS_PER_FLOOR - 1],
                     char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                     int entityCounts[NUM_FLOORS][ROOMS_PER_FLOOR]) {
    for (int f = 0; f < NUM_FLOORS; f++) {
        for (int r = 0; r < ROOMS_PER_FLOOR; r++) {
            if (r < ROOMS_PER_FLOOR - 1) horizontalConn[f][r] = CONN_NONE;
            entityCounts[f][r] = 0;
            for (int e = 0; e < MAX_ENTITIES_PER_ROOM; e++) roomEntities[f][r][e] = ENT_NONE;
        }
    }

    FILE* fp = fopen(filename, "r");
    if (fp == nullptr) return false;

    // Heap line buffers, freed below on every path.
    char* header = new char[MAX_LINE_LEN];
    char* row = new char[MAX_LINE_LEN];
    bool floorParsed[NUM_FLOORS] = {false};
    int parsedFloors = 0;

    while (fgets(header, MAX_LINE_LEN, fp) != nullptr) {
        int startCols[ROOMS_PER_FLOOR];
        int floor = findFloorHeader(header, startCols);
        if (floor == 0 || floorParsed[floor - 1]) continue;
        if (fgets(row, MAX_LINE_LEN, fp) == nullptr) break;

        parseConnectors(header, startCols, horizontalConn[floor - 1]);
        parseEntities(header, row, startCols, roomEntities[floor - 1], entityCounts[floor - 1]);
        floorParsed[floor - 1] = true;
        parsedFloors++;
    }

    delete[] header;
    delete[] row;
    fclose(fp);
    return parsedFloors == NUM_FLOORS;
}

bool loadInitialState(const char* filename,
                      int& playerFloor, int& playerRoom,
                      int& energy, int& time, int& score,
                      char inventory[MAX_INVENTORY_CAPACITY], int& inventoryCount,
                      bool objectives[NUM_OBJECTIVES], int& emergencyTripsLeft) {
    FILE* fp = fopen(filename, "r");
    if (fp == nullptr) return false;

    playerFloor = 0;            // 0 means the player chooses the start room
    playerRoom = 0;
    energy = INITIAL_ENERGY;
    time = INITIAL_TIME;
    score = INITIAL_SCORE;
    inventoryCount = 0;
    emergencyTripsLeft = 0;
    for (int i = 0; i < MAX_INVENTORY_CAPACITY; i++) inventory[i] = ENT_NONE;
    for (int i = 0; i < NUM_OBJECTIVES; i++) objectives[i] = false;

    char line[MAX_LINE_LEN];
    while (fgets(line, MAX_LINE_LEN, fp) != nullptr) {
        char* colon = strchr(line, ':');
        if (colon == nullptr) continue;
        *colon = '\0';
        char* key = line;
        char* value = colon + 1;
        trimWhitespace(key);
        trimWhitespace(value);

        int number = 0;
        bool isNumber = sscanf(value, "%d", &number) == 1;
        if (stringEquals(key, "INITIAL_ENERGY") && isNumber) energy = clampInt(number, 0, MAX_ENERGY);
        else if (stringEquals(key, "INITIAL_TIME") && isNumber) time = clampInt(number, 0, MAX_TIME);
        else if (stringEquals(key, "INITIAL_SCORE") && isNumber) score = clampInt(number, 0, SCORE_MAXIMUM);
        else if (stringEquals(key, "START_ROOM")) {
            int f = 0, r = 0;
            if (parseRoomId(value, f, r)) {
                playerFloor = f;
                playerRoom = r;
            }
        } else if (stringEquals(key, "INITIAL_INVENTORY") && !stringEquals(value, "NONE")) {
            for (const char* p = value; *p != '\0'; p++) {
                if (isEntitySymbol(*p)) addItem(inventory, inventoryCount, *p);
            }
        }
    }
    fclose(fp);
    return energy > 0 && time > 0;
}

// A start room is valid if it exists and the Train Boarding Platform (F5-R2)
// is reachable from it through the map's passages (breadth-first search).
bool validateStartingRoom(int startFloor, int startRoom,
                          const char horizontalConn[NUM_FLOORS][ROOMS_PER_FLOOR - 1]) {
    if (startFloor < 1 || startFloor > NUM_FLOORS || startRoom < 1 || startRoom > ROOMS_PER_FLOOR) return false;

    bool visited[NUM_FLOORS][ROOMS_PER_FLOOR] = {{false}};
    int queueF[TOTAL_ROOMS];
    int queueR[TOTAL_ROOMS];
    int head = 0, tail = 0;
    queueF[tail] = startFloor;
    queueR[tail] = startRoom;
    tail++;
    visited[startFloor - 1][startRoom - 1] = true;

    while (head < tail) {
        int f = queueF[head];
        int r = queueR[head];
        head++;
        if (f == 5 && r == 2) return true;
        for (int nf = 1; nf <= NUM_FLOORS; nf++) {
            for (int nr = 1; nr <= ROOMS_PER_FLOOR; nr++) {
                char type;
                if (visited[nf - 1][nr - 1]) continue;
                if (!isDirectlyConnected(f, r, nf, nr, horizontalConn, type)) continue;
                visited[nf - 1][nr - 1] = true;
                queueF[tail] = nf;
                queueR[tail] = nr;
                tail++;
            }
        }
    }
    return false;
}
