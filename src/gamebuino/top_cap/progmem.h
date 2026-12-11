#ifndef TOP_CAP_PROGMEM_H
#define TOP_CAP_PROGMEM_H

#include <avr/pgmspace.h>

// PROGMEM constants: sprites, menu strings, help pages, setup choices and
// the level badges. Everything here is flash-resident read-only data;
// mutable state stays in top_cap.ino.

// 'bottle0', 8x8px
const byte spr_bottle0[] PROGMEM = {8,    8,    0x40, 0xa0, 0x40,
                                    0x40, 0x40, 0x42, 0xbd, 0x42};
// 'bottle1', 8x8px
const byte spr_bottle1[] PROGMEM = {8,    8,    0x7e, 0xbd, 0x43,
                                    0x03, 0x03, 0x03, 0x05, 0x02};

const byte title[] PROGMEM = {
    64,   36,   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0f, 0xe0, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x1f, 0xf0, 0x00, 0x00, 0x00, 0x00, 0xff,
    0xf0, 0x3f, 0xf8, 0x1f, 0xf0, 0x00, 0x01, 0xff, 0xf8, 0x3c, 0x7c, 0x1f,
    0xfc, 0x00, 0x01, 0xff, 0xf8, 0x70, 0x1c, 0x1f, 0xfe, 0x00, 0x01, 0x8f,
    0x18, 0xf0, 0x1e, 0x1f, 0xff, 0x00, 0x00, 0x0f, 0x00, 0xe0, 0x0e, 0x1e,
    0x0f, 0x80, 0x00, 0x0f, 0x00, 0xe0, 0x0e, 0x1e, 0x07, 0x80, 0x00, 0x0f,
    0x00, 0xe0, 0x0e, 0x1e, 0x03, 0xc0, 0x00, 0x0f, 0x00, 0x70, 0x1c, 0x1e,
    0x03, 0xc0, 0x00, 0x0f, 0x00, 0x78, 0x3c, 0x1e, 0x03, 0xc0, 0x00, 0x0f,
    0x00, 0x3c, 0x78, 0x1e, 0x03, 0xc0, 0x00, 0x0f, 0x00, 0x3f, 0xf8, 0x1e,
    0x03, 0xc0, 0x00, 0x0f, 0x00, 0x1f, 0xf0, 0x1e, 0x07, 0x80, 0x00, 0x0f,
    0x00, 0x07, 0xc0, 0x1e, 0x0f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f,
    0xff, 0x00, 0x00, 0x00, 0x00, 0x07, 0xc0, 0x1f, 0xfe, 0x00, 0x00, 0x3f,
    0xc0, 0x3f, 0xf0, 0x1f, 0xfc, 0x00, 0x00, 0x7f, 0xe0, 0x7f, 0xf8, 0x1f,
    0xf0, 0x00, 0x00, 0xff, 0xf0, 0xfc, 0x7c, 0x1e, 0x00, 0x00, 0x01, 0xe0,
    0x78, 0xe0, 0x1c, 0x1e, 0x00, 0x00, 0x01, 0xc0, 0x38, 0x00, 0x1e, 0x1e,
    0x00, 0x00, 0x01, 0xc0, 0x00, 0x00, 0x0e, 0x1e, 0x00, 0x00, 0x01, 0xc0,
    0x00, 0x03, 0xfe, 0x1e, 0x00, 0x00, 0x01, 0xc0, 0x00, 0x1f, 0xfe, 0x1e,
    0x00, 0x00, 0x01, 0xc0, 0x00, 0x3f, 0xfe, 0x1e, 0x00, 0x00, 0x01, 0xc0,
    0x38, 0x7c, 0x0e, 0x1e, 0x00, 0x00, 0x01, 0xe0, 0x78, 0xf0, 0x0e, 0x1e,
    0x00, 0x00, 0x00, 0xff, 0xf0, 0xe0, 0x1e, 0x1e, 0x00, 0x00, 0x00, 0x7f,
    0xe0, 0xe0, 0x3f, 0x1e, 0x00, 0x00, 0x00, 0x3f, 0xc0, 0xff, 0xff, 0x9e,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xf7, 0x80, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x1f, 0xc3, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00};

const char optPlay[] PROGMEM = "Play";
const char optStats[] PROGMEM = "Statistics";
const char optHelp[] PROGMEM = "Help";
const char optResume[] PROGMEM = "Resume";
const char optExit[] PROGMEM = "Exit";
const char optResetStats[] PROGMEM = "Reset statistics";
const char optCancel[] PROGMEM = "Cancel";

const char *const startMenu[] PROGMEM = {optPlay, optStats, optHelp};
const char *const pauseMenu[] PROGMEM = {optResume, optStats, optHelp, optExit};
const char *const statsResetMenu[] PROGMEM = {optResetStats, optCancel};

// Help page: a title (< 12 chars) and text (< 80 chars, \n = newline).
// The texts live in PROGMEM (individual arrays, since PSTR/F are not
// allowed in global initializers); the page table itself is PROGMEM too,
// so its pointer members must be read with pgm_read_word.
struct HelpPage {
    const char *title; // PROGMEM string
    const char *text;  // PROGMEM string
};

const char helpTitles[][12] PROGMEM = {"TOP CAP", "GOAL",    "MOVES",
                                       "BLOCKS",  "STUCK",   "CONTROLS",
                                       "AI BOTS", "LAYOUTS", "SPEED"};

// clang-format off

// formatting is intentional, don't change
const char helpText0[] PROGMEM =
    /*********||*********/
    "  Board game for 2\n"
    "   players, 15 min\n\n"
    " By Enrico Gandolfo,\n"
    "        2024";

const char helpText1[] PROGMEM =
    /*********||*********/
    "   Move one of your\n"
    " caps to the rival's"
    "    bottle corner\n"
    "       to win.";
    
const char helpText2[] PROGMEM =
    /*********||*********/
    "  Move one of your\n"
    " caps. The distance"
    "    equals the caps\n"
    "      around it,\n"
    "     both colors.";

const char helpText3[] PROGMEM =
    /*********||*********/
    "  You can't land on\n"
    "  or pass over any\n"
    "  cap, nor your own\n"
    "    bottle corner.";

const char helpText4[] PROGMEM =
    /*********||*********/
    " If none of your caps"
    "   can move on your\n"
    "    turn, you lose.";

const char helpText5[] PROGMEM =
    /*********||*********/
    " Arrows: select cell\n\n"
    " \26  change direction\n"
    "  \25 confirm move\n"
    " \27  pause menu";

const char helpText6[] PROGMEM =
    /*********||*********/
    "  AI opponent levels\n"
    "        L1-L4.\n"
    "    Higher levels\n"
    "    search deeper\n"
    "   and play better.";

const char helpText7[] PROGMEM =
    /*********||*********/
    "   Choose a start\n"
    "   layout (00-31).\n"
    "    They are all\n"
    "    balanced and\n"
    "  mirror-symmetric.";

const char helpText8[] PROGMEM =
    /*********||*********/
    "   Game speed 1-4:\n"
    "    slower at 1,\n"
    "    faster at 4.\n"
    " AIs play faster too.";

// clang-format on

const HelpPage helpPages[] PROGMEM = {
    {helpTitles[0], helpText0}, {helpTitles[1], helpText1},
    {helpTitles[2], helpText2}, {helpTitles[3], helpText3},
    {helpTitles[4], helpText4}, {helpTitles[5], helpText5},
    {helpTitles[6], helpText6}, {helpTitles[7], helpText7},
    {helpTitles[8], helpText8}};
#define NUM_HELP_PAGES (sizeof(helpPages) / sizeof(helpPages[0]))

// Setup choices: 1-char, packed in a string (no per-choice pointer).
#define NUM_CHOICES(a) (sizeof(a) - 1)
// Statistics table header: the first player's choices column by column
// (H = human, 1-4 = AI levels); the rows are the second player's.
const char statsHeader[] PROGMEM = "H1234";

// Statistics page titles, centered above the table: page 0 shows the
// games played, page 1 the games won by the first player (P0).
const char statsTitles[][13] PROGMEM = {"GAMES: TOTAL", "GAMES: WON  "};
#define NUM_STATS_PAGES (sizeof(statsTitles) / sizeof(statsTitles[0]))

// Statistics footer, shown on both pages: BTN_B resets the counters.
const char statsFooter[] PROGMEM = "\26 reset";

// Setup-screen footer: BTN_A starts the game.
const char setupFooter[] PROGMEM = "\25 play";

const char p0Choices[] PROGMEM = "H1234";
const char p1Choices[] PROGMEM = "1234";
const char speedChoices[] PROGMEM = "1234";

// 3x2 level badge rows (bit 0..2 = left..right pixel), indexed [row][level]
// with level 0 = Human (X.X over both rows). AI badges have a black pixel
// count equal to the level number (L1 = 1 pixel ... L4 = 4 pixels).
const uint8_t LEVEL_BADGE[2][5] PROGMEM = {{5, 0, 0, 2, 2}, {5, 2, 5, 5, 7}};

// Sounds
const uint16_t patternA[] PROGMEM = {0x0045, 0x0118, 0x0000};
// Fast victory fanfare: C5 E5 G5 C6 - pause - G5 C6 (held); durations in
// frames (20 FPS), word = (duration << 8) | (pitch << 2), pitch 63 = rest.
const uint16_t patternVictory[] PROGMEM = {0x0268, 0x0278, 0x0288, 0x0298,
                                           0x02FC, 0x0288, 0x0698, 0x0000};
// Sad-trombone "wah wah waaah" for a win by stalemate (rival stuck):
// descending semitones G5 F#5 F5, then E5 held.
const uint16_t patternStuck[] PROGMEM = {0x0388, 0x0384, 0x0380, 0x067C,
                                         0x0000};

#endif // TOP_CAP_PROGMEM_H