// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gametank_machine.c
//      Purpose :   The GameTank : its main processor, memory, registers and frame
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The processor is built in this file (c02_execute.h). Its memory is eight 8K pieces, each read through a pointer. One that has
//      no pointer is done by _ReadSlowly() : the registers, and the picture's memory while the blitter is using it.
//
//      Time is counted in the main processor's cycles. It runs to the end of a line, or to the next interrupt if that is sooner, and
//      the blitter, the VIA and the sound processor are only brought up to a time when something needs them.
//
//      A line is 227 cycles, and a frame 262 lines. The NMI is at the start of the first, if it is wanted. The picture starts
//      at the 17th, two lines to a row, and a row is taken as it is then.
//

#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "6522.h"
#include "blitter_module.h"
#include "acp_module.h"
#include "gametank_module.h"
#ifdef CPU_DEBUGGER
#include "c02_debugger.h"
#define EXECUTE(n)      DBGExecute(n)
#else
#define EXECUTE(n)      C02Execute(n)
#endif
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define FLAG_SECOND     (0x02)                                                      // The television has the second page of the framebuffer
#define FLAG_NMI        (0x04)                                                      // An NMI each frame
#define FLAG_FRAMES     (0x20)                                                      // The CPU sees the framebuffer, not the sprites
#define RAM_SIZE        (0x8000)
#define PIECE           (0x2000)

static uint8_t *ram,*frames,*sprites;
static uint8_t blank[PIECE];                                                        // Where there is no cartridge
static const uint8_t *readable[8];                                                  // The eight pieces. NULL : slowly
static uint8_t *writable[8];
static VIA via;
static uint8_t flags = 0,banks = 0;                                                 // $2007 and $2005
static int64_t clock = 0;                                                           // Now, between instructions
static int64_t sliceEnd = 0;                                                        // Where the processor is running to
static int times = 1;                                                               // Turbo : how many of the processor's cycles are one
static int owed = 0;                                                                // Its cycles, up to sliceEnd
static bool isTurbo = false;
static int line = 0;

// *******************************************************************************************
//
//                                         Its memory
//
// *******************************************************************************************

static inline int64_t _Now(int left) { return sliceEnd - 1 - left / times; }        // With this many cycles left when the instruction ends

/**
 * @brief      What is at 4000 to 7FFF : one of the framebuffer's pages, or a quarter of one of the sprites'. NULL if it is the blitter.
 */
static uint8_t *_Picture(void) {
    if (flags & FLAG_BLITTER) return NULL;
    if (flags & FLAG_FRAMES) return frames + ((banks & BANK_FRAME) ? BLT_PAGE : 0);
    return sprites + ((banks & BANK_SPRITES) * 4 + BLTQuadrant()) * BLT_PAGE;
}

static void KEEPINRAM(_MapPicture)(void) {
    uint8_t *p = BLTIsBusy() ? NULL : _Picture();
    readable[2] = writable[2] = p;
    readable[3] = writable[3] = (p == NULL) ? NULL : p + PIECE;
}

static void _MapRAM(void) { readable[0] = writable[0] = ram + ((banks >> 6) & 3) * PIECE; }

void MCHCartridgeMoved(void) {
    for (int i = 0;i < 4;i++) {
        const uint8_t *bank = cartridge.banks[i >> 1];
        readable[4 + i] = cartridge.isReadSlowly ? NULL : (bank == NULL) ? blank : bank + (i & 1) * PIECE;
    }
}

static void KEEPINRAM(_SetInterrupt)(int64_t now) {
    static bool was = false;
    const bool is = BLTInterrupt() || ((via.ier & 0x7F) && VIAInterrupt(&via,now));
    if (is != was || is) C02SetIRQ(is);
    was = is;
}

/**
 * @brief      The blitter gets to a time. It may finish, and then its memory can be used quickly again.
 */
static void KEEPINRAM(_RunBlitter)(int64_t now) {
    if (!BLTIsBusy()) return;
    BLTRun(now);
    if (!BLTIsBusy()) _MapPicture();
}

/**
 * @brief      Something has changed when the next interrupt is, or whether there is one.
 */
static void KEEPINRAM(_InterruptsChanged)(int64_t now) { _SetInterrupt(now);C02StopExecution(); }

static uint8_t KEEPINRAM(_ReadSlowly)(uint16_t address,int left) {
    const int64_t now = _Now(left);
    if (address >= 0x8000) return CARRead(address);
    if (address >= 0x4000) {
        _RunBlitter(now);
        const uint8_t *p = _Picture();
        return (p == NULL) ? address >> 8 : p[address & 0x3FFF];
    }
    if (address >= 0x3000) return AUDRead(address & 0xFFF,now);
    if (address >= 0x2800) {
        const uint8_t data = VIARead(&via,address & 15,now);
        if (via.ier & 0x7F) _InterruptsChanged(now);
        return data;
    }
    if ((address & 0x0E) == 0x08) return PADRead(address & 1);
    return address >> 8;                                                            // Nothing is there : what was last on the bus
}

static void KEEPINRAM(_SetBanks)(uint8_t data) {
    banks = data;
    BLTSetMode(flags,banks);
    _MapRAM();_MapPicture();
}

static void KEEPINRAM(_SetFlags)(uint8_t data,int64_t now) {
    const uint8_t changed = flags ^ data;
    flags = data;
    BLTSetMode(flags,banks);
    _MapPicture();
    if ((changed & FLAG_NMI) && (data & FLAG_NMI) && line == 0) C02NMI();           // (It is still the time for it.)
    if (changed & FLAG_IRQ) _InterruptsChanged(now);
}

static void KEEPINRAM(_WriteRegister)(uint16_t address,uint8_t data,int64_t now) {
    switch (address & 15) {
        case 0: AUDWrite(ACP_RESET,0,data,now);break;
        case 1: AUDWrite(ACP_NMI,0,data,now);break;
        case 5: _RunBlitter(now);_SetBanks(data);break;
        case 6: AUDWrite(ACP_RATE,0,data,now);break;
        case 7: _RunBlitter(now);_SetFlags(data,now);break;
    }
}

static void KEEPINRAM(_WriteSlowly)(uint16_t address,uint8_t data,int left) {
    const int64_t now = _Now(left);
    if (address >= 0x8000) { if (cartridge.isWritten) CARWrite(address,data);return; }
    if (address >= 0x4000) {
        _RunBlitter(now);
        uint8_t *p = _Picture();
        if (p != NULL) { p[address & 0x3FFF] = data;return; }
        BLTWrite(address & 7,data,now);
        if ((address & 7) == BLT_START) { _MapPicture();if (flags & FLAG_IRQ) _InterruptsChanged(now); }
        return;
    }
    if (address >= 0x3000) { AUDWrite(ACP_MEMORY,address,data,now);return; }
    if (address >= 0x2800) {
        const int reg = address & 15;
        VIAWrite(&via,reg,data,now);
        if (reg == VIA_ORA || reg == VIA_ORA_NH || reg == VIA_DDRA) CARPort(VIAGetPortOutputs(&via,VIA_PORT_A,now));
        if ((via.ier & 0x7F) || reg == VIA_IER) _InterruptsChanged(now);
        return;
    }
    _WriteRegister(address,data,now);
}

static inline __attribute__((always_inline)) uint8_t _Read(uint16_t address,int left) {
    const uint8_t *p = readable[address >> 13];
    return __builtin_expect(p != NULL,1) ? p[address & (PIECE - 1)] : _ReadSlowly(address,left);
}

static inline __attribute__((always_inline)) void _Write(uint16_t address,uint8_t data,int left) {
    uint8_t *p = writable[address >> 13];
    if (__builtin_expect(p != NULL,1)) p[address & (PIECE - 1)] = data; else _WriteSlowly(address,data,left);
}

#define C02_READ(a)             _Read(a,0)
#define C02_WRITE(a,d)          _Write(a,d,0)
#define C02_READ_AT(a,left)     _Read(a,left)
#define C02_WRITE_AT(a,d,left)  _Write(a,d,left)
#define C02_LEFT_AFTER                                                              // (The time is what is left after the instruction.)
#include "c02_execute.h"

// *******************************************************************************************
//
//                                    From outside, and the debugger
//
// *******************************************************************************************

uint8_t MCHPeek(uint16_t address) {
    const uint8_t *p = readable[address >> 13];
    if (p != NULL) return p[address & (PIECE - 1)];
    if (address >= 0x8000) return CARRead(address);
    if (address >= 0x4000) { p = _Picture();return (p == NULL) ? BLTRegister(address & 7) : p[address & 0x3FFF]; }
    if (address >= 0x3000) return acpRAM[address & 0xFFF];
    if (address >= 0x2800) {
        const uint8_t shown[16] = { via.orB,via.orA,via.ddrB,via.ddrA,via.t1Until,via.t1Until >> 8,via.t1Latch,via.t1Latch >> 8,
                                    via.t2Counter,via.t2Counter >> 8,via.sr,via.acr,via.pcr,via.ifr,via.ier,via.orA };
        return shown[address & 15];
    }
    switch (address & 15) {
        case 5: return banks;
        case 6: return ACPRate();
        case 7: return flags;
    }
    return address >> 8;
}

void MCHPoke(uint16_t address,uint8_t data) {
    uint8_t *p = writable[address >> 13];
    if (p != NULL) { p[address & (PIECE - 1)] = data;return; }
    if (address < 0x8000 || cartridge.kind == CART_BATTERY) { sliceEnd = clock + 1;_WriteSlowly(address,data,0); }
}

#ifdef CPU_DEBUGGER
static uint8_t _SoundPeek(uint16_t address) { return acpRAM[address & 0xFFF]; }
static void _SoundStep(void) { AUDAdvance(clock);AUDCatchUp();ACPStep(); }
static bool _SoundIsAhead(void) { return ACPTime() > clock * ACP_TIMES; }
static void _SoundBreaks(int a,int b) { AUDCatchUp();ACPSetBreaks(a,b); }
static const DBGSECOND soundProcessor = { &acpCPU,_SoundPeek,_SoundStep,_SoundIsAhead,_SoundBreaks,ACPIsBroken,ACPContinue };

static void _DebuggerLines(int n,char *buffer) {                                    // At most 17 characters, or 9 for 1 to 3
    switch (n) {
        case 0: sprintf(buffer,"BNK\t%02X\tFL\t%02X",banks,flags);break;
        case 1: sprintf(buffer,"LN\t%d",line);break;
        case 2: sprintf(buffer,"ROM\t%02X",CARBank());break;
        case 3: sprintf(buffer,"RT\t%02X",ACPRate());break;
        case 4: sprintf(buffer,"BLT\t%02X,%02X %s",BLTRegister(BLT_VX),BLTRegister(BLT_VY),BLTIsBusy() ? "BUSY" : "DONE");break;
        case 5: sprintf(buffer,"FR\t%02X,%02X",BLTRegister(BLT_GX),BLTRegister(BLT_GY));break;
        case 6: sprintf(buffer,"SZ\t%02X,%02X",BLTRegister(BLT_WIDTH),BLTRegister(BLT_HEIGHT));break;
    }
}

//
//      F3's pages : all of the RAM, the sound's, the framebuffer, the sprites, then the cartridge 64K at a time.
//
#define FIRST_CARTRIDGE (11)
static uint8_t _Page(int page,uint16_t offset) {
    if (page == 0) return ram[offset & (RAM_SIZE - 1)];
    if (page == 1) return acpRAM[offset & 0xFFF];
    if (page == 2) return frames[offset & (BLT_FRAMES - 1)];
    if (page < FIRST_CARTRIDGE) return sprites[(page - 3) * 4 * BLT_PAGE + offset];
    const int bank = (page - FIRST_CARTRIDGE) * 4 + (offset >> 14);
    return (bank < CARBanks()) ? CARPeek(bank,offset) : 0xFF;
}
#endif

// *******************************************************************************************
//
//                                          Running it
//
// *******************************************************************************************

static uint8_t *_Allocate(int size,bool isQuick) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    uint8_t *p = isQuick ? heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL) : NULL;
    return (p != NULL) ? p : heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

bool MCHInitialise(void) {
    ram = _Allocate(RAM_SIZE,true);frames = _Allocate(BLT_FRAMES,true);sprites = _Allocate(BLT_SPRITES,false);
    memset(blank,0xFF,sizeof(blank));
    if (ram == NULL || frames == NULL || sprites == NULL || !CARInitialise() || !VIDInitialise()) return false;
    BLTInitialise(frames,sprites);
    #ifdef CPU_DEBUGGER
    DBGSetMachine(MCHPeek,_DebuggerLines,MCHReset);
    DBGSetSecond(&soundProcessor);
    DBGSetPages(_Page,FIRST_CARTRIDGE + 32,0);
    #endif
    return true;
}

void MCHReset(void) {
    memset(ram,0,RAM_SIZE);memset(frames,0,BLT_FRAMES);memset(sprites,0,BLT_SPRITES);
    flags = banks = 0;owed = 0;line = 0;
    BLTReset();VIAReset(&via,clock);PADReset();CARReset();AUDReset(clock);
    BLTSetMode(flags,banks);
    _MapRAM();_MapPicture();MCHCartridgeMoved();
    C02Reset();
    #ifdef CPU_DEBUGGER
    DBGAfterReset();
    #endif
}

int64_t MCHClock(void) { return clock; }
void MCHSetTurbo(int on) { isTurbo = on != 0;if (!isTurbo) { times = 1;owed = 0; } }
int MCHGetTurbo(void) { return isTurbo; }

/**
 * @brief      More, if a frame took less time than there is, or less.
 */
void MCHAdjustTurbo(int taken,int most) {
    if (!isTurbo) return;
    const int was = times;
    if (taken > most && times > 1) times -= (taken > most * 5 / 4 && times > 2) ? 2 : 1;
    else if (times < MCH_MOST_TIMES && taken * (times + 2) / (times + 1) < most) times++;
    if (times != was) owed = 0;
}

/**
 * @brief      Run the processor to a time. It may go a few cycles past, and then has less to do the next time.
 */
static void KEEPINRAM(_RunTo)(int64_t until) {
    MCHSTATISTICS *statistics = MCHGetStatistics();
    while (clock < until) {
        int64_t next = until;
        if (BLTIsBusy() && (flags & FLAG_IRQ)) {
            if (BLTDoneAt() <= clock) _RunBlitter(clock); else if (BLTDoneAt() < next) next = BLTDoneAt();
        }
        if (via.ier & 0x7F) {
            const uint32_t wait = VIACyclesToInterrupt(&via,clock);
            if (wait > 0 && wait < next - clock) next = clock + wait;
        }
        _SetInterrupt(clock);
        owed += (int)(next - clock) * times;sliceEnd = next;
        if (owed > 0) {
            const int run = EXECUTE(owed);
            owed -= run;statistics->cycles += run;
            if (run == 0 && !COMAppRunning()) owed = 0;                             // (The debugger, as it is being closed)
        }
        clock = next;
        if (owed > 0) { clock -= owed / times;owed %= times; }                      // Stopped before the end, as something changed
        #ifdef CPU_DEBUGGER
        if (DBGIsStopped()) { AUDAdvance(clock);AUDCatchUp(); }                     // The debugger shows both.
        #endif
    }
}

static void KEEPINRAM(_TakeRow)(int row) {
    static MCHLINE l;
    _RunBlitter(clock);
    l.row = row;
    memcpy(l.pixels,frames + ((flags & FLAG_SECOND) ? BLT_PAGE : 0) + row * MCH_WIDTH,MCH_WIDTH);
    VIDLine(&l);
}

/**
 * @brief      Run a frame.
 *
 * @param[in]  draw  Show it
 */
void KEEPINRAM(MCHRunFrame)(bool draw) {
    #ifdef CPU_DEBUGGER
    DBGNewFrame();
    #endif
    const int64_t start = clock;
    PADUpdate();
    if (cartridge.kind == CART_NONE) {                                              // Nothing to run
        clock = start + MCH_FRAME;
        AUDAdvance(clock);
        if (draw) for (int row = 0;row < MCH_ROWS;row++) _TakeRow(row);
        return;
    }
    if (flags & FLAG_NMI) C02NMI();
    for (line = 0;line < MCH_LINES;line++) {
        if (draw && line >= MCH_FIRST && (line & 1) == 0) _TakeRow((line - MCH_FIRST) >> 1);
        _RunTo(start + (int64_t)(line + 1) * MCH_LINE);
        AUDAdvance(clock);
    }
    if (draw) for (int row = (MCH_LINES - MCH_FIRST) >> 1;row < MCH_ROWS;row++) _TakeRow(row);
    _RunBlitter(clock);
    CARUpdate();
}
