#include "simulator.h"
#include "physics.h"
#include "switches.h"
#include "logger.h"
#include "level.h"
#include "viewer_iface.h"
#include "util.h"
#include <cstdio>
#include <cstring>

// Modular simulation loop using primitive variables

static void printHelp() {
    printHeader("COMMANDS");
    printf("  move F<f>-R<r>   go to a connected room   (door/stair -2E -1T, window -3E -2T, lift -4E -3T)\n");
    printf("  inspect          search this room          (-1E -1T, reveals clue digits)\n");
    printf("  collect <sym>    pick up an item           (-1E -1T)   e.g. collect <\n");
    printf("  use <sym>        use an inventory item     (-1E -1T)   e.g. use %%\n");
    printf("  unlock <code>    open the cabinet in F5-R1 (-1E -1T)   e.g. unlock 427\n");
    printf("  look | map | status | objectives | help\n");
    printf("  save | load      pause / resume using ./out/savegame.txt\n");
    printf("  quit             save and exit\n");
}

static void printResources(int energy, int time, int score) {
    printf(" -> Energy %d | Time %d | Score %d\n", energy, time, score);
}

// Lists every room reachable in one step from the current room.
static void renderExits(int floor, int room, const char horizontalConn[NUM_FLOORS][ROOMS_PER_FLOOR - 1]) {
    printf(" Exits    : ");
    bool any = false;
    for (int f = 1; f <= NUM_FLOORS; f++) {
        for (int r = 1; r <= ROOMS_PER_FLOOR; r++) {
            char type;
            if (!isDirectlyConnected(floor, room, f, r, horizontalConn, type)) continue;
            const char* kind = "door";
            if (type == CONN_WINDOW) kind = "window";
            else if (type == CONN_LOCKED_DOOR) kind = "locked door";
            else if (type == CONN_STAIRS) kind = "stairs";
            else if (type == CONN_LIFT1) kind = "lift 1";
            else if (type == CONN_LIFT2) kind = "lift 2";
            printf("%sF%d-R%d (%s)", any ? ", " : "", f, r, kind);
            any = true;
        }
    }
    printf("%s\n", any ? "" : "none");
}

static void showRoom(int floor, int room,
                     const char horizontalConn[NUM_FLOORS][ROOMS_PER_FLOOR - 1],
                     const char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                     const int entityCounts[NUM_FLOORS][ROOMS_PER_FLOOR]) {
    renderRoomDetails(floor, room, roomEntities, entityCounts[floor - 1][room - 1]);
    renderExits(floor, room, horizontalConn);
}

static int findEntity(const char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                      int floor, int room, int entityCount, char symbol) {
    for (int i = 0; i < entityCount && i < MAX_ENTITIES_PER_ROOM; i++) {
        if (roomEntities[floor - 1][room - 1][i] == symbol) return i;
    }
    return -1;
}

static bool removeRoomEntity(char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                             int floor, int room, int& entityCount, char symbol) {
    int idx = findEntity(roomEntities, floor, room, entityCount, symbol);
    if (idx < 0) return false;
    char* slots = roomEntities[floor - 1][room - 1];   // pointer to this room's entity row
    for (int i = idx; i < entityCount - 1; i++) slots[i] = slots[i + 1];
    entityCount--;
    slots[entityCount] = ENT_NONE;
    return true;
}

bool handleMoveCommand(int targetFloor, int targetRoom,
                       int& currentFloor, int& currentRoom,
                       int& energy, int& time,
                       const char horizontalConn[NUM_FLOORS][ROOMS_PER_FLOOR - 1],
                       const char inventory[MAX_INVENTORY_CAPACITY], int inventoryCount,
                       int& emergencyTripsLeft, bool lift2Operational) {
    char type = CONN_NONE;
    if (!isDirectlyConnected(currentFloor, currentRoom, targetFloor, targetRoom, horizontalConn, type)) {
        if (type == CONN_SOLID_WALL) printf(" A solid wall blocks the way to F%d-R%d.\n", targetFloor, targetRoom);
        else printf(" F%d-R%d is not directly connected to this room.\n", targetFloor, targetRoom);
        return false;
    }
    if (!canTraverse(targetFloor, targetRoom, type, inventory, inventoryCount, emergencyTripsLeft, lift2Operational)) {
        if (type == CONN_LOCKED_DOOR) printf(" The door is locked. You need the Master Key.\n");
        else if (type == CONN_LIFT2) printf(" Lift 2 is offline. Install the Fuse in F3-R4 and carry the Lift Pass,\n"
                                            " or carry an Emergency Access Card with trips left.\n");
        else printf(" You cannot pass that way.\n");
        return false;
    }

    int dE = COST_MOVE_ORDINARY_ENERGY, dT = COST_MOVE_ORDINARY_TIME;
    if (type == CONN_WINDOW) {
        dE = COST_MOVE_WINDOW_ENERGY;
        dT = COST_MOVE_WINDOW_TIME;
    } else if (type == CONN_LIFT1 || type == CONN_LIFT2) {
        dE = COST_MOVE_LIFT_ENERGY;
        dT = COST_MOVE_LIFT_TIME;
    }
    if (type == CONN_LIFT2 && !lift2Operational) {
        emergencyTripsLeft--;
        printf(" Emergency trip used on Lift 2 (%d left).\n", emergencyTripsLeft);
    }
    applyResourceDelta(energy, time, dE, dT);
    currentFloor = targetFloor;
    currentRoom = targetRoom;
    printf(" You move to F%d-R%d (%s).\n", currentFloor, currentRoom, getRoomName(currentFloor, currentRoom));
    return true;
}

bool handleInspectCommand(int currentFloor, int currentRoom,
                          int& energy, int& time,
                          const char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                          int entityCount,
                          bool objectives[NUM_OBJECTIVES], int& score) {
    applyResourceDelta(energy, time, COST_INSPECT_ENERGY, COST_INSPECT_TIME);
    printf(" You search %s carefully.\n", getRoomName(currentFloor, currentRoom));
    const char clueSymbols[3] = {ENT_CLUE_4, ENT_CLUE_2, ENT_CLUE_7};
    const int clueFlags[3] = {OBJ_CLUE_4, OBJ_CLUE_2, OBJ_CLUE_7};
    bool foundAny = false;
    for (int i = 0; i < 3; i++) {
        if (findEntity(roomEntities, currentFloor, currentRoom, entityCount, clueSymbols[i]) < 0) continue;
        foundAny = true;
        if (objectives[clueFlags[i]]) {
            printf(" Clue digit %c was already recorded.\n", clueSymbols[i]);
        } else {
            objectives[clueFlags[i]] = true;
            applyScoreDelta(score, SCORE_CLUE_FOUND);
            printf(" You discover clue digit %c! (+%d)\n", clueSymbols[i], SCORE_CLUE_FOUND);
        }
    }
    if (!foundAny) printf(" No clue digits here.\n");
    return true;
}

bool handleCollectCommand(char itemSymbol, int currentFloor, int currentRoom,
                          int& energy, int& time, int& score,
                          char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                          int& entityCount,
                          char inventory[MAX_INVENTORY_CAPACITY], int& inventoryCount,
                          bool objectives[NUM_OBJECTIVES]) {
    if (findEntity(roomEntities, currentFloor, currentRoom, entityCount, itemSymbol) < 0) {
        printf(" There is no '%c' in this room.\n", itemSymbol);
        return false;
    }
    switch (itemSymbol) {
        case ENT_CAT:
            printf(" The cat is too scared. Use the Cat Carrier here (use @).\n");
            return false;
        case ENT_PASSENGER:
            printf(" The passenger needs treatment. Use the Medical Kit here (use %%).\n");
            return false;
        case ENT_CONTROL_PANEL:
            printf(" The Control Panel is fixed to the wall. Use the Fuse here (use *).\n");
            return false;
        case ENT_CLUE_4:
        case ENT_CLUE_2:
        case ENT_CLUE_7:
            printf(" Clue digits are recorded with 'inspect'.\n");
            return false;
        case ENT_CABINET_TRAIN_KEY:
            if (!objectives[OBJ_CABINET_UNLOCKED]) {
                printf(" The cabinet is locked. Enter the code with 'unlock <code>'.\n");
                return false;
            }
            break;
        default:
            break;
    }
    bool consumable = (itemSymbol == ENT_ENERGY_PACK || itemSymbol == ENT_EMERGENCY_TOOLKIT ||
                       itemSymbol == ENT_OBSERVATION_TOKEN);
    if (!consumable && inventoryCount >= MAX_INVENTORY_CAPACITY) {
        printf(" Your inventory is full.\n");
        return false;
    }

    applyResourceDelta(energy, time, COST_ITEM_PICKUP_ENERGY, COST_ITEM_PICKUP_TIME);
    removeRoomEntity(roomEntities, currentFloor, currentRoom, entityCount, itemSymbol);

    if (itemSymbol == ENT_ENERGY_PACK) {
        applyResourceDelta(energy, time, BONUS_ENERGY_PACK, 0);
        printf(" Energy Pack used: +%d Energy.\n", BONUS_ENERGY_PACK);
        return true;
    }
    if (itemSymbol == ENT_EMERGENCY_TOOLKIT) {
        applyResourceDelta(energy, time, BONUS_EMERGENCY_TOOLKIT, 0);
        printf(" Emergency Toolkit used: +%d Energy.\n", BONUS_EMERGENCY_TOOLKIT);
        return true;
    }
    if (itemSymbol == ENT_OBSERVATION_TOKEN) {
        applyResourceDelta(energy, time, 0, BONUS_OBSERVATION_TOKEN);
        printf(" Observation Token used: +%d Time.\n", BONUS_OBSERVATION_TOKEN);
        return true;
    }

    addItem(inventory, inventoryCount, itemSymbol);
    printf(" Collected %s.\n", getEntityName(itemSymbol));
    if (itemSymbol == ENT_MASTER_KEY) {
        objectives[OBJ_MASTER_KEY] = true;
        applyScoreDelta(score, SCORE_KEY_COLLECT);
    } else if (itemSymbol == ENT_FUSE) {
        objectives[OBJ_FUSE_COLLECTED] = true;
    } else if (itemSymbol == ENT_LIFT_PASS) {
        objectives[OBJ_LIFT_PASS] = true;
        applyScoreDelta(score, SCORE_LIFT_PASS);
    } else if (itemSymbol == ENT_CAT_CARRIER) {
        objectives[OBJ_CAT_CARRIER] = true;
    } else if (itemSymbol == ENT_CABINET_TRAIN_KEY) {
        objectives[OBJ_TRAIN_KEY] = true;
        applyScoreDelta(score, SCORE_TRAIN_KEY);
    }
    return true;
}

bool handleUseCommand(char itemSymbol, int currentFloor, int currentRoom,
                      int& energy, int& time, int& score,
                      char inventory[MAX_INVENTORY_CAPACITY], int& inventoryCount,
                      bool objectives[NUM_OBJECTIVES]) {
    if (!hasItem(inventory, inventoryCount, itemSymbol)) {
        printf(" You are not carrying '%c'.\n", itemSymbol);
        return false;
    }
    bool here = false;
    if (itemSymbol == ENT_MEDICAL_KIT) {
        here = (currentFloor == 4 && currentRoom == 1 && !objectives[OBJ_PASSENGER_RESCUED]);
        if (here) {
            applyResourceDelta(energy, time, COST_ITEM_USE_ENERGY, COST_ITEM_USE_TIME);
            removeItem(inventory, inventoryCount, ENT_MEDICAL_KIT);
            objectives[OBJ_PASSENGER_RESCUED] = true;
            applyScoreDelta(score, SCORE_RESCUE_PASSENGER);
            printf(" You treat the injured passenger. Rescued! (+%d)\n", SCORE_RESCUE_PASSENGER);
        }
    } else if (itemSymbol == ENT_CAT_CARRIER) {
        here = (currentFloor == 3 && currentRoom == 3 && !objectives[OBJ_CAT_SECURED]);
        if (here) {
            applyResourceDelta(energy, time, COST_ITEM_USE_ENERGY, COST_ITEM_USE_TIME);
            objectives[OBJ_CAT_SECURED] = true;
            applyScoreDelta(score, SCORE_SECURE_CAT);
            printf(" The cat is safely in the carrier. Secured! (+%d)\n", SCORE_SECURE_CAT);
        }
    } else if (itemSymbol == ENT_FUSE) {
        here = (currentFloor == 3 && currentRoom == 4);
        if (here) {
            here = installFuseControlPanel(inventory, inventoryCount, objectives, score);
            if (here) {
                applyResourceDelta(energy, time, COST_ITEM_USE_ENERGY, COST_ITEM_USE_TIME);
                printf(" Fuse installed in the Control Panel. (+%d)\n", SCORE_INSTALL_FUSE);
            }
        }
    } else if (itemSymbol == ENT_CABINET_TRAIN_KEY) {
        here = (currentFloor == 5 && currentRoom == 2);
        if (here && (!objectives[OBJ_PASSENGER_RESCUED] || !objectives[OBJ_CAT_SECURED])) {
            printf(" You cannot leave anyone behind: rescue the passenger and secure the cat first.\n");
            return false;
        }
        if (here) {
            applyResourceDelta(energy, time, COST_ITEM_USE_ENERGY, COST_ITEM_USE_TIME);
            objectives[OBJ_TRAIN_PREPARED] = true;
            applyScoreDelta(score, SCORE_PREPARE_TRAIN);
            printf(" The Train Key turns. The last train is prepared and everyone boards! (+%d)\n", SCORE_PREPARE_TRAIN);
            bool fullMission = true;
            for (int i = 0; i < OBJ_MISSION_WON; i++) {
                if (i != OBJ_LIFT2_ACTIVE && !objectives[i]) fullMission = false;
            }
            if (fullMission) {
                applyScoreDelta(score, SCORE_MISSION_VICTORY);
                printf(" Full mission complete! (+%d)\n", SCORE_MISSION_VICTORY);
            }
            objectives[OBJ_MISSION_WON] = true;
        }
    } else if (itemSymbol == ENT_MASTER_KEY) {
        printf(" The Master Key opens the F3-R1 / F3-R2 door automatically when you move through it.\n");
        return false;
    }
    if (!here) printf(" There is nothing to use the %s on here.\n", getEntityName(itemSymbol));
    return here;
}

bool handleUnlockCabinetCommand(const char* code, int currentFloor, int currentRoom,
                                bool objectives[NUM_OBJECTIVES], int& score,
                                char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                                int& entityCount) {
    if (findEntity(roomEntities, currentFloor, currentRoom, entityCount, ENT_CABINET_TRAIN_KEY) < 0) {
        printf(" There is no cabinet here.\n");
        return false;
    }
    if (objectives[OBJ_CABINET_UNLOCKED]) {
        printf(" The cabinet is already open.\n");
        return false;
    }
    if (!(objectives[OBJ_CLUE_4] && objectives[OBJ_CLUE_2] && objectives[OBJ_CLUE_7])) {
        printf(" The keypad stays dark. Find all three clue digits first.\n");
        return false;
    }
    if (!verifyCabinetCode(code, objectives)) {
        printf(" Wrong code.\n");
        return false;
    }
    objectives[OBJ_CABINET_UNLOCKED] = true;
    applyScoreDelta(score, SCORE_CABINET_UNLOCK);
    printf(" Click! The cabinet opens and reveals the Train Key (collect ^). (+%d)\n", SCORE_CABINET_UNLOCK);
    return true;
}

bool checkEndConditions(int energy, int time, const bool objectives[NUM_OBJECTIVES]) {
    return objectives[OBJ_MISSION_WON] || energy <= 0 || time <= 0;
}

// Reads one trimmed command line from standard input. Returns false at end of input.
static bool readCommand(char line[MAX_LINE_LEN]) {
    if (fgets(line, MAX_LINE_LEN, stdin) == nullptr) return false;
    trimWhitespace(line);
    return true;
}

void runSimulation(int& playerFloor, int& playerRoom,
                   int& energy, int& time, int& score,
                   char inventory[MAX_INVENTORY_CAPACITY], int& inventoryCount,
                   bool objectives[NUM_OBJECTIVES], int& emergencyTripsLeft,
                   char horizontalConn[NUM_FLOORS][ROOMS_PER_FLOOR - 1],
                   char roomEntities[NUM_FLOORS][ROOMS_PER_FLOOR][MAX_ENTITIES_PER_ROOM],
                   int entityCounts[NUM_FLOORS][ROOMS_PER_FLOOR]) {
    char line[MAX_LINE_LEN];
    printHelp();

    // --- Start: choose a room or resume a saved game ---
    bool started = false;
    while (!started) {
        printf("\nEnter a start room (e.g. F1-R2) or LOAD to resume: ");
        if (!readCommand(line)) {
            printf("\nNo input. Exiting.\n");
            return;
        }
        char word[MAX_LINE_LEN];
        strncpy(word, line, MAX_LINE_LEN - 1);
        word[MAX_LINE_LEN - 1] = '\0';
        toUpperCase(word);
        if (stringEquals(word, "LOAD")) {
            if (loadGameStateFromFile(PATH_SAVEGAME, playerFloor, playerRoom, energy, time, score,
                                      inventory, inventoryCount, objectives, emergencyTripsLeft,
                                      roomEntities, entityCounts) &&
                !objectives[OBJ_MISSION_WON] && !objectives[OBJ_MISSION_FAILED]) {
                printf(" Saved game resumed.\n");
                started = true;
            } else {
                printf(" No valid unfinished save found in %s.\n", PATH_SAVEGAME);
            }
            continue;
        }
        int f = 0, r = 0;
        if (playerFloor != 0) {
            f = playerFloor;   // start room fixed by initial-state file
            r = playerRoom;
        } else if (!parseRoomId(line, f, r)) {
            printf(" Invalid room. Use the form F<1-5>-R<1-4>.\n");
            continue;
        }
        if (!validateStartingRoom(f, r, horizontalConn)) {
            printf(" F%d-R%d cannot reach the Train Boarding Platform.\n", f, r);
            continue;
        }
        playerFloor = f;
        playerRoom = r;
        resetAuditLog(PATH_AUDIT);
        appendAuditEntry(PATH_AUDIT, playerFloor, playerRoom, "START", true, energy, time, score);
        started = true;
    }

    renderAsciiBuilding(playerFloor, playerRoom);
    renderDashboard(playerFloor, playerRoom, energy, time, score, inventory, inventoryCount, emergencyTripsLeft);
    showRoom(playerFloor, playerRoom, horizontalConn, roomEntities, entityCounts);

    // --- Main command loop ---
    bool gameOver = false;
    while (!gameOver) {
        printf("\n[F%d-R%d] > ", playerFloor, playerRoom);
        if (!readCommand(line)) {
            printf("\nEnd of input: game paused and saved.\n");
            saveGameStateToFile(PATH_SAVEGAME, playerFloor, playerRoom, energy, time, score, inventory,
                                inventoryCount, objectives, emergencyTripsLeft, roomEntities, entityCounts);
            return;
        }
        if (line[0] == '\0') continue;

        char original[MAX_LINE_LEN];
        strncpy(original, line, MAX_LINE_LEN - 1);
        original[MAX_LINE_LEN - 1] = '\0';
        char* verb = strtok(line, " \t");
        char* arg = strtok(nullptr, " \t");
        toUpperCase(verb);

        int& here = entityCounts[playerFloor - 1][playerRoom - 1];
        bool lift2Operational = objectives[OBJ_LIFT2_ACTIVE];
        bool isAction = true;
        bool ok = false;

        if (stringEquals(verb, "MOVE") || stringEquals(verb, "GO")) {
            int f = 0, r = 0;
            if (!parseRoomId(arg, f, r)) printf(" Usage: move F<1-5>-R<1-4>\n");
            else ok = handleMoveCommand(f, r, playerFloor, playerRoom, energy, time, horizontalConn,
                                        inventory, inventoryCount, emergencyTripsLeft, lift2Operational);
        } else if (stringEquals(verb, "INSPECT")) {
            ok = handleInspectCommand(playerFloor, playerRoom, energy, time, roomEntities, here, objectives, score);
        } else if (stringEquals(verb, "COLLECT") || stringEquals(verb, "TAKE")) {
            if (arg == nullptr || strlen(arg) != 1) printf(" Usage: collect <symbol>   e.g. collect <\n");
            else ok = handleCollectCommand(arg[0], playerFloor, playerRoom, energy, time, score,
                                           roomEntities, here, inventory, inventoryCount, objectives);
            if (ok && arg[0] == ENT_EMERGENCY_CARD) {
                emergencyTripsLeft = EMERGENCY_TRIPS_PER_CARD;
                printf(" The card allows %d emergency trips on Lift 2.\n", EMERGENCY_TRIPS_PER_CARD);
            }
        } else if (stringEquals(verb, "USE")) {
            if (arg == nullptr || strlen(arg) != 1) printf(" Usage: use <symbol>   e.g. use %%\n");
            else ok = handleUseCommand(arg[0], playerFloor, playerRoom, energy, time, score,
                                       inventory, inventoryCount, objectives);
        } else if (stringEquals(verb, "UNLOCK")) {
            if (arg == nullptr) printf(" Usage: unlock <code>\n");
            else ok = handleUnlockCabinetCommand(arg, playerFloor, playerRoom, objectives, score, roomEntities, here);
            if (ok) applyResourceDelta(energy, time, COST_ITEM_USE_ENERGY, COST_ITEM_USE_TIME);
        } else {
            isAction = false;
            if (stringEquals(verb, "LOOK")) {
                showRoom(playerFloor, playerRoom, horizontalConn, roomEntities, entityCounts);
            } else if (stringEquals(verb, "MAP")) {
                renderAsciiBuilding(playerFloor, playerRoom);
            } else if (stringEquals(verb, "STATUS")) {
                renderDashboard(playerFloor, playerRoom, energy, time, score, inventory, inventoryCount, emergencyTripsLeft);
            } else if (stringEquals(verb, "OBJECTIVES")) {
                renderObjectivesChecklist(objectives);
            } else if (stringEquals(verb, "HELP")) {
                printHelp();
            } else if (stringEquals(verb, "CLEAR")) {
                clearScreen();
            } else if (stringEquals(verb, "SAVE") || stringEquals(verb, "QUIT") || stringEquals(verb, "EXIT")) {
                bool saved = saveGameStateToFile(PATH_SAVEGAME, playerFloor, playerRoom, energy, time, score,
                                                 inventory, inventoryCount, objectives, emergencyTripsLeft,
                                                 roomEntities, entityCounts);
                printf(saved ? " Game saved to %s\n" : " Could not save to %s\n", PATH_SAVEGAME);
                appendAuditEntry(PATH_AUDIT, playerFloor, playerRoom, original, saved, energy, time, score);
                if (!stringEquals(verb, "SAVE")) return;
            } else if (stringEquals(verb, "LOAD")) {
                bool loaded = loadGameStateFromFile(PATH_SAVEGAME, playerFloor, playerRoom, energy, time, score,
                                                    inventory, inventoryCount, objectives, emergencyTripsLeft,
                                                    roomEntities, entityCounts);
                printf(loaded ? " Saved game loaded.\n" : " No valid save found; current game unchanged.\n");
                if (loaded) renderDashboard(playerFloor, playerRoom, energy, time, score, inventory,
                                            inventoryCount, emergencyTripsLeft);
            } else {
                printf(" Unknown command. Type 'help'.\n");
            }
        }

        if (!isAction) continue;
        appendAuditEntry(PATH_AUDIT, playerFloor, playerRoom, original, ok, energy, time, score);
        if (!ok) {
            printf(" (Rejected: no Energy or Time used.)\n");
            continue;
        }

        bool nowActive = objectives[OBJ_FUSE_INSTALLED] && hasItem(inventory, inventoryCount, ENT_LIFT_PASS);
        if (nowActive && !objectives[OBJ_LIFT2_ACTIVE]) printf(" Lift 2 hums back to life: it is now operational!\n");
        objectives[OBJ_LIFT2_ACTIVE] = nowActive;

        printResources(energy, time, score);
        if (stringEquals(verb, "MOVE") || stringEquals(verb, "GO")) {
            showRoom(playerFloor, playerRoom, horizontalConn, roomEntities, entityCounts);
        }
        gameOver = checkEndConditions(energy, time, objectives);
    }

    // --- Termination: victory or defeat ---
    bool victory = objectives[OBJ_MISSION_WON];
    if (!victory) objectives[OBJ_MISSION_FAILED] = true;
    printHeader(victory ? "MISSION ACCOMPLISHED" : "MISSION FAILED");
    if (!victory) printf(" %s ran out before the train could leave.\n", energy <= 0 ? "Energy" : "Time");
    renderDashboard(playerFloor, playerRoom, energy, time, score, inventory, inventoryCount, emergencyTripsLeft);
    renderObjectivesChecklist(objectives);
    saveGameStateToFile(PATH_SAVEGAME, playerFloor, playerRoom, energy, time, score, inventory,
                        inventoryCount, objectives, emergencyTripsLeft, roomEntities, entityCounts);
    writeGameSummaryReport(PATH_SUMMARY, score, energy, time, objectives, victory);
    printf(" Summary written to %s\n", PATH_SUMMARY);
}
