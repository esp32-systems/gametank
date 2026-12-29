// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      input.c
//      Purpose :   Keys for the emulator itself, gamepads, and starting cartridges
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Ctrl-Escape     Turn it off and on
//      Ctrl-F12        Turbo
//
//      A gamepad's A, B and C are its bottom, right and left buttons, and the top one is A too. Start is start.
//
//      -press is for tests : "60:s 70:- 100:ra/l" holds player 1's start from frame 60 to 70, then right and A from frame 100,
//      when player 2 has left. The letters are l r u d a b c s.
//

#include <stdlib.h>
#include <string.h>
#include "gametank.h"
#include "gametank_module.h"
#include "usb_keycodes.h"
#include "input.h"
#include "menu.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#endif

#define CTRL            (0x11)                                                      // Either
#define DEAD            (64)                                                        // A stick this near its middle is there

static volatile bool resetWanted = false,turboWanted = false;
static const char *presses = NULL;                                                  // What is left of -press

static void _KeyChanged(uint8_t code,uint8_t modifiers,bool isDown) {               // (This is in the keyboard's task.)
    if (!isDown || MENKey(code)) return;
    #ifdef CPU_DEBUGGER
    DBGKeyPressed(code);
    #endif
    if (code == KEY_ESC && (modifiers & CTRL)) resetWanted = true;
    if (code == KEY_F12 && (modifiers & CTRL)) turboWanted = true;
}

void INPInitialise(void) { KBDSetKeyHandler(_KeyChanged); }

bool INPStartFile(const char *name) {
    if (!CARInsert(name)) return false;
    MCHReset();
    return true;
}

static const char letters[] = "lrudabcs";                                           // PAD_xxx, from bit 0

bool INPSetPresses(const char *text) {
    for (const char *p = text;*p != '\0';) {
        if (strtol(p,(char **)&p,10) < 0 || *p++ != ':') return false;
        p += strspn(p,"lrudabcs/-");
        if (*p != '\0' && *p++ != ' ') return false;
    }
    presses = text;
    return true;
}

void INPFrame(uint32_t frame) {
    while (presses != NULL && *presses != '\0') {
        char *p;
        if (frame < strtoul(presses,&p,10)) return;
        uint8_t held[2] = { 0,0 };
        int n = 0;
        for (p++;*p != '\0' && *p != ' ';p++) {
            if (*p == '/') n = 1;
            const char *letter = strchr(letters,*p);
            if (letter != NULL) held[n] |= 1 << (letter - letters);
        }
        PADHold(0,held[0]);PADHold(1,held[1]);
        presses = (*p == ' ') ? p + 1 : p;
    }
}

void INPUpdate(void) {
    for (int i = 0;i < 2;i++) {
        const HIDGAMEPAD *p = HIDReadGamepad(i);
        uint8_t bits = 0;
        if (p != NULL && p->connected) {
            const int x = (p->dx != 0) ? p->dx * 128 : p->lx,y = (p->dy != 0) ? p->dy * 128 : p->ly;
            bits = ((x < -DEAD) ? PAD_LEFT : 0) | ((x > DEAD) ? PAD_RIGHT : 0) | ((y < -DEAD) ? PAD_UP : 0) | ((y > DEAD) ? PAD_DOWN : 0) |
                   ((p->buttons & (HIDPAD_A | HIDPAD_Y)) ? PAD_A : 0) | ((p->buttons & HIDPAD_B) ? PAD_B : 0) |
                   ((p->buttons & HIDPAD_X) ? PAD_C : 0) | ((p->buttons & HIDPAD_MENU) ? PAD_START : 0);
        }
        PADSetGamepad(i,bits);
    }
    if (turboWanted) { turboWanted = false;MCHSetTurbo(!MCHGetTurbo()); }
    if (resetWanted) { resetWanted = false;MCHReset(); }
}
