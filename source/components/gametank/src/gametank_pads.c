// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gametank_pads.c
//      Purpose :   The two gamepads, and the keys that are gamepads
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      They are a Mega Drive's : each has a select line, for half of its buttons or the other half. Reading a port changes its line
//      afterwards, and puts the other port's low. A button that is down is 0.
//
//          Select low      0 0 up, down, start, A          (bits 0 and 1 are low, 2 down, 3 up, 4 A, 5 start)
//          Select high     right, left, down, up, B, C     (bits 0 to 5)
//
//      Bit 6 isn't used, and bit 7 is the select line.
//

#include "keyboard_module.h"
#include "usb_keycodes.h"
#include "gametank_module.h"

typedef struct { uint8_t code,button; } KEYBUTTON;

//
//      Two sets of keys. Either can be player 1's.
//
static const KEYBUTTON arrows[] = {
    { KEY_LEFT,PAD_LEFT },{ KEY_RIGHT,PAD_RIGHT },{ KEY_UP,PAD_UP },{ KEY_DOWN,PAD_DOWN },
    { KEY_Z,PAD_A },{ KEY_X,PAD_B },{ KEY_C,PAD_C },{ KEY_ENTER,PAD_START },{ KEY_SPACE,PAD_A },{ 0,0 }
};
static const KEYBUTTON letters[] = {
    { KEY_A,PAD_LEFT },{ KEY_D,PAD_RIGHT },{ KEY_W,PAD_UP },{ KEY_S,PAD_DOWN },
    { KEY_G,PAD_A },{ KEY_H,PAD_B },{ KEY_J,PAD_C },{ KEY_T,PAD_START },{ 0,0 }
};
static const struct { const char *name;const KEYBUTTON *keys[2]; } layouts[PAD_LAYOUTS] = {
    { "Arrows 1, WASD 2",{ arrows,letters } },
    { "WASD 1, arrows 2",{ letters,arrows } },
    { "Not used",{ NULL,NULL } }
};

static int layout = 0;
static uint8_t pads[2],held[2],keys[2];                                             // From gamepads, control.py and the keyboard
static uint8_t buttons[2];                                                          // All of them
static bool isHigh[2];                                                              // The select lines

void PADReset(void) { isHigh[0] = isHigh[1] = false; }
void PADSetGamepad(int n,uint8_t b) { pads[n & 1] = b; }
void PADHold(int n,uint8_t b) { held[n & 1] = b; }
void PADSetKeys(int n) { layout = n; }
int PADGetKeys(void) { return layout; }
const char *PADKeysName(int n) { return layouts[n].name; }

/**
 * @brief      A pad can't be pushed left and right, or up and down. A keyboard can.
 */
static uint8_t _Possible(uint8_t b) {
    if ((b & (PAD_LEFT | PAD_RIGHT)) == (PAD_LEFT | PAD_RIGHT)) b &= ~(PAD_LEFT | PAD_RIGHT);
    if ((b & (PAD_UP | PAD_DOWN)) == (PAD_UP | PAD_DOWN)) b &= ~(PAD_UP | PAD_DOWN);
    return b;
}

void PADUpdate(void) {
    for (int n = 0;n < 2;n++) {
        keys[n] = 0;
        for (const KEYBUTTON *k = layouts[layout].keys[n];k != NULL && k->code != 0;k++) if (KBDIsUSBKeyDown(k->code)) keys[n] |= k->button;
        buttons[n] = _Possible(pads[n] | held[n] | keys[n]);
    }
}

uint8_t PADRead(int port) {
    const uint8_t b = buttons[port];
    uint8_t down = ((b & PAD_UP) ? 0x08 : 0) | ((b & PAD_DOWN) ? 0x04 : 0);
    const bool high = isHigh[port];
    if (high) down |= ((b & PAD_LEFT) ? 0x02 : 0) | ((b & PAD_RIGHT) ? 0x01 : 0) | ((b & PAD_B) ? 0x10 : 0) | ((b & PAD_C) ? 0x20 : 0);
    else down |= 0x03 | ((b & PAD_A) ? 0x10 : 0) | ((b & PAD_START) ? 0x20 : 0);
    isHigh[port] = !high;isHigh[port ^ 1] = false;
    return (high ? 0xFF : 0x7F) & ~down;
}
