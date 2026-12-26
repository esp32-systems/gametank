// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      flash.c
//      Purpose :   The cartridge's flash memory, an M29F160 (top boot) used a byte at a time
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Commands, after AA to AAA and 55 to 555 :
//
//          A0          Then a byte is written. It can only change 1s to 0s
//          80          Then AA, 55 again, and 30 to a sector, or 10 to AAA : it is erased, to FF
//          90          It says what it is, instead of its memory, until F0
//          20          "Bypass" : A0 alone, until 90 then 00
//
//      Everything is done at once, where a real one takes microseconds for a byte, and about a second for a sector.
//

#include <string.h>
#include "flash_module.h"

#define MAKER           (0x01)                                                      // As the M29F family says
#define DEVICE          (0xD2)                                                      // M29F160FT, with bytes

enum { READING,UNLOCKED,COMMAND,PROGRAM,ERASING,ERASING_UNLOCKED,ERASE,LOCKING };

static uint8_t *memory;
static int state = READING;
static bool bypass = false,identifies = false,written = false;
static uint8_t changed[FLS_BLOCKS];

void FLSInitialise(uint8_t *to) { memory = to;state = READING;bypass = identifies = written = false;memset(changed,0,sizeof(changed)); }
bool FLSIsReading(void) { return !identifies; }
bool FLSHasChanged(int block) { return changed[block]; }
void FLSSetChanged(int block) { changed[block] = true; }
bool FLSWasWritten(void) { const bool was = written;written = false;return was; }

static void _Erase(uint32_t from,uint32_t size) {
    memset(memory + from,0xFF,size);
    memset(changed + from / FLS_BLOCK,true,size / FLS_BLOCK);
    written = true;
}

/**
 * @brief      31 sectors are 64K. The last 64K is 32K, 8K, 8K and 16K.
 */
static void _EraseSector(uint32_t address) {
    if (address < 0x1F0000) _Erase(address & 0x1F0000,0x10000);
    else if (address < 0x1F8000) _Erase(0x1F0000,0x8000);
    else if (address < 0x1FC000) _Erase(address & 0x1FE000,0x2000);
    else _Erase(0x1FC000,0x4000);
}

void FLSWrite(uint32_t address,uint8_t data) {
    const uint32_t low = address & 0xFFF;
    switch (state) {
        case PROGRAM:
            memory[address] &= data;changed[address / FLS_BLOCK] = true;written = true;
            state = READING;
            return;
        case UNLOCKED:
            state = (low == 0x555 && data == 0x55) ? COMMAND : READING;
            return;
        case COMMAND:
            state = READING;
            if (low != 0xAAA) return;
            if (data == 0xA0) state = PROGRAM;
            if (data == 0x80) state = ERASING;
            if (data == 0x90) identifies = true;
            if (data == 0x20) bypass = true;
            return;
        case ERASING:
            state = (low == 0xAAA && data == 0xAA) ? ERASING_UNLOCKED : READING;
            return;
        case ERASING_UNLOCKED:
            state = (low == 0x555 && data == 0x55) ? ERASE : READING;
            return;
        case ERASE:
            state = READING;
            if (data == 0x30) _EraseSector(address);
            if (data == 0x10 && low == 0xAAA) _Erase(0,FLS_SIZE);
            return;
        case LOCKING:                                                               // The 00 after 90
            state = READING;
            if (data == 0x00) bypass = false;
            return;
    }
    if (data == 0xF0) { identifies = false;return; }
    if (bypass && data == 0xA0) state = PROGRAM;
    else if (bypass && data == 0x90) state = LOCKING;
    else if (low == 0xAAA && data == 0xAA) state = UNLOCKED;
}

uint8_t FLSRead(uint32_t address) {
    if (!identifies) return memory[address];
    return (address & 2) ? ((address & 4) ? 0 : DEVICE) : ((address & 4) ? 0 : MAKER); // (Sectors aren't protected.)
}
