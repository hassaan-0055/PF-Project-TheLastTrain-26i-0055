#include "util.h"
#include "config.h"
#include <cstdio>
#include <cstring>
#include <cctype>

// Primitive helper utilities, clamping, and screen control

int clampInt(int val, int minVal, int maxVal) {
    if (val < minVal) return minVal;
    if (val > maxVal) return maxVal;
    return val;
}

// Removes leading and trailing whitespace in place using two pointers.
void trimWhitespace(char* str) {
    if (str == nullptr) return;
    char* start = str;
    while (*start != '\0' && isspace((unsigned char)*start)) start++;
    char* end = start + strlen(start);
    while (end > start && isspace((unsigned char)*(end - 1))) end--;
    *end = '\0';
    if (start != str) memmove(str, start, (size_t)(end - start) + 1);
}

bool stringEquals(const char* a, const char* b) {
    if (a == nullptr || b == nullptr) return false;
    return strcmp(a, b) == 0;
}

void toUpperCase(char* str) {
    if (str == nullptr) return;
    for (char* p = str; *p != '\0'; p++) *p = (char)toupper((unsigned char)*p);
}

// Accepts "F<floor>-R<room>" (case-insensitive) and validates both bounds.
bool parseRoomId(const char* text, int& floor, int& room) {
    if (text == nullptr || strlen(text) != 5) return false;
    if (toupper((unsigned char)text[0]) != 'F' || text[2] != '-' ||
        toupper((unsigned char)text[3]) != 'R') return false;
    if (!isdigit((unsigned char)text[1]) || !isdigit((unsigned char)text[4])) return false;
    int f = text[1] - '0';
    int r = text[4] - '0';
    if (f < 1 || f > NUM_FLOORS || r < 1 || r > ROOMS_PER_FLOOR) return false;
    floor = f;
    room = r;
    return true;
}

void printHeader(const char* title) {
    printf("\n==================== %s ====================\n", title);
}

void clearScreen() {
    printf("\033[2J\033[H");
}
