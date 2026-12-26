// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      blitter.c
//      Purpose :   The GameTank's blitter
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It draws a pixel each cycle : the first in the cycle after START was written. Nothing is done as time goes by. BLTRun()
//      does all that it has by a time, and is called before anything that could show the difference : something is changed,
//      or its memories are used, or a line of the picture is taken.
//
//      Six 8 bit counters : where it is in the picture (VX,VY) and in the sprites (GX,GY), and how much is left (W,H). At the end of
//      a row VX, GX and W start again. If they are written while it draws, that is when it is noticed. The colour, the flips
//      and the flags are used as they are.
//
//      A flip turns over all 8 bits of a sprite's address, so what is written to GX is turned over too.
//

#include <string.h>
#include "common_module.h"
#include "blitter_module.h"

typedef uint32_t __attribute__((may_alias)) WORD;

static uint8_t *frames,*sprites;                                                    // Its memories
static uint8_t registers[8];
static uint8_t flags,banks;
static struct { uint8_t vx,vy,gx,gy,w,h; } at;                                      // The counters
static bool busy,finished;
static int64_t next;                                                                // When the next pixel is drawn
static int quadrant;

void BLTInitialise(uint8_t *framesMemory,uint8_t *spritesMemory) { frames = framesMemory;sprites = spritesMemory; }

void BLTReset(void) {
    memset(registers,0,sizeof(registers));memset(&at,0,sizeof(at));
    flags = banks = 0;busy = finished = false;next = 0;quadrant = 0;
}

void BLTSetMode(uint8_t newFlags,uint8_t newBanks) { flags = newFlags;banks = newBanks; }
bool KEEPINRAM(BLTIsBusy)(void) { return busy; }
bool KEEPINRAM(BLTInterrupt)(void) { return finished && (flags & FLAG_IRQ); }
int BLTQuadrant(void) { return quadrant; }
uint8_t BLTRegister(int reg) { return registers[reg & 7]; }

static inline int _Counted(uint8_t n) { return (n == 0) ? 256 : n; }

int64_t KEEPINRAM(BLTDoneAt)(void) {
    const int width = _Counted(registers[BLT_WIDTH] & 0x7F),rows = (at.h == 0) ? 1 : at.h;
    return next + _Counted(at.w) + (int64_t)(rows - 1) * width;
}

/**
 * @brief      Draw some pixels that are together in the picture, and in the sprites (forwards, or backwards).
 */
static inline void _Copy(uint8_t *to,const uint8_t *from,int step,int count) {
    if (flags & FLAG_OPAQUE) {
        if (step > 0) { memcpy(to,from,count);return; }
        for (;count > 0;count--,from--) *to++ = *from;
        return;
    }
    if (step > 0) {
        while (count > 0) {
            if (count >= 4 && (((uintptr_t)from | (uintptr_t)to) & 3) == 0) {       // Four at once, if they are all to be drawn, or none
                const uint32_t four = *(const WORD *)from;
                if (four == 0) { to += 4;from += 4;count -= 4;continue; }
                if (((four - 0x01010101) & ~four & 0x80808080) == 0) { *(WORD *)to = four;to += 4;from += 4;count -= 4;continue; }
            }
            const uint8_t c = *from++;
            if (c != 0) *to = c;
            to++;count--;
        }
        return;
    }
    for (;count > 0;count--,from--,to++) if (*from != 0) *to = *from;
}

/**
 * @brief      Draw some of a row.
 */
static void KEEPINRAM(_Row)(int count) {
    const uint8_t flipX = (registers[BLT_WIDTH] & 0x80) ? 0xFF : 0,flipY = (registers[BLT_HEIGHT] & 0x80) ? 0xFF : 0;
    const uint8_t gy = at.gy ^ flipY;
    const bool isLong = (flags & FLAG_LONG) != 0;
    const bool isDrawn = (flags & FLAG_BLITTER) && !((at.vy & 0x80) && (banks & BANK_CLIP_Y));
    uint8_t *row = frames + ((banks & BANK_FRAME) ? BLT_PAGE : 0) + ((at.vy & 0x7F) << 7);
    const uint8_t *page = sprites + ((banks & BANK_SPRITES) << 16) + ((gy & 0x80) << 8) + ((gy & 0x7F) << 7);
    const uint8_t colour = ~registers[BLT_COLOUR];
    while (count > 0) {
        int run = 128 - (at.vx & 0x7F);                                             // Not past the edge of the picture,
        const int unit = isLong ? 128 : 16;                                         // nor of the sprites
        if (run > unit - (at.gx & (unit - 1))) run = unit - (at.gx & (unit - 1));
        if (run > count) run = count;
        const uint8_t gx = at.gx ^ flipX;
        if (isDrawn && !((at.vx & 0x80) && (banks & BANK_CLIP_X))) {
            uint8_t *to = row + (at.vx & 0x7F);
            if (!(flags & FLAG_FILL)) _Copy(to,page + ((gx & 0x80) << 7) + (gx & 0x7F),flipX ? -1 : 1,run);
            else if (colour != 0 || (flags & FLAG_OPAQUE)) memset(to,colour,run);
        }
        quadrant = ((gy >> 7) << 1) | (gx >> 7);
        at.vx += run;
        at.gx = isLong ? at.gx + run : (at.gx & 0xF0) | ((at.gx + run) & 0x0F);
        count -= run;
    }
}

void KEEPINRAM(BLTRun)(int64_t now) {
    while (busy && next <= now) {
        const int left = _Counted(at.w);
        const int64_t time = now - next + 1;
        const int count = (time < left) ? (int)time : left;
        _Row(count);
        next += count;at.w = left - count;
        if (count < left) return;
        at.vx = registers[BLT_VX];at.gx = registers[BLT_GX];at.w = registers[BLT_WIDTH] & 0x7F;
        at.vy++;
        at.gy = (flags & FLAG_LONG) ? at.gy + 1 : (at.gy & 0xF0) | ((at.gy + 1) & 0x0F);
        if (at.h > 0) at.h--;
        if (at.h == 0) { busy = false;finished = true; }
    }
}

void KEEPINRAM(BLTWrite)(int reg,uint8_t data,int64_t now) {
    BLTRun(now);
    registers[reg & 7] = data;
    if ((reg & 7) != BLT_START) return;
    finished = false;
    if (!(data & 1)) return;
    at.vx = registers[BLT_VX];at.vy = registers[BLT_VY];
    at.gx = registers[BLT_GX];at.gy = registers[BLT_GY];
    at.w = registers[BLT_WIDTH] & 0x7F;at.h = registers[BLT_HEIGHT] & 0x7F;
    busy = true;next = now + 1;
}
