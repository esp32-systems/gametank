// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      acp.c
//      Purpose :   The GameTank's audio coprocessor : a 65C02, 4K of RAM, a counter and a DAC
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      It has the 4K at every address, and what it writes at 8000 to FFFF goes to the DAC's latch too. The counter gives a tick each
//      so many cycles : the DAC takes what is in its latch, and the 65C02 has an interrupt. That lasts only 4 of its cycles, so it is
//      lost if they are masked.
//
//      The rate register : bit 7 lets the 65C02 run, and the others are how long a tick is. The counter is always counting,
//      and the end of a reset waits for it.
//

#include <string.h>
#include "common_module.h"
#include "acp_module.h"

#define SHORTEST        (16 * ACP_TIMES)                                            // Ticks closer than this are done together.

C02STATE acpCPU;
uint8_t acpRAM[ACP_RAM_SIZE];
uint8_t acpWrote[ACP_RAM_SIZE];

static uint8_t rate = 0,latch = 0,level = 0;
static bool inReset = true,broken = false;
static int breaks[2] = { -1,-1 };
static int64_t now = 0,tickAt = 0;

#define C02_CORE            acpCPU
#define C02_RESET           _CoreReset
#define C02_EXECUTE         _CoreExecute
#define C02_IRQ_PULSE
#define C02_IDLE
#define C02_READ(a)         (acpRAM[(a) & (ACP_RAM_SIZE - 1)])
#define C02_WRITE(a,d)      { const uint16_t _wa = (a);const uint8_t _wd = (d);const int _wo = _wa & (ACP_RAM_SIZE - 1);acpRAM[_wo] = _wd;acpWrote[_wo] = 1;if (_wa & 0x8000) latch = _wd; }
static void _CoreReset(void);
static int _CoreExecute(int cycles);
#define C02_LEFT_AFTER
#include "c02_execute.h"

/**
 * @return     Its cycles from one tick to the next.
 */
static inline int _Period(void) { return ((((rate & 0x7F) << 1) | (rate & 1)) + 1) * ACP_TIMES; }

void ACPInitialise(int64_t time) {
    now = time;tickAt = now + 256 * ACP_TIMES;
    rate = 0;latch = level = 0;inReset = true;broken = false;
    memset(acpRAM,0,sizeof(acpRAM));memset(acpWrote,0,sizeof(acpWrote));
    _CoreReset();
    ACPOutput(level,now);
}

int64_t ACPTime(void) { return now; }
bool ACPIsRunning(void) { return (rate & 0x80) && !inReset; }
uint8_t ACPRate(void) { return rate; }
bool KEEPINRAM(ACPIsBroken)(void) { return __atomic_load_n(&broken,__ATOMIC_ACQUIRE); }

static void _SetBreak(void) {
    acpCPU.breakAddress[0] = breaks[0];acpCPU.breakAddress[1] = breaks[1];
    if (breaks[0] >= 0 || breaks[1] >= 0) acpCPU.lines |= C02_LINE_BREAK; else acpCPU.lines &= ~C02_LINE_BREAK;
}
void ACPSetBreaks(int address,int address2) { breaks[0] = address;breaks[1] = address2;_SetBreak(); }

void KEEPINRAM(ACPWrite)(int what,uint16_t address,uint8_t data) {
    switch (what) {
        case ACP_MEMORY:
            address &= ACP_RAM_SIZE - 1;
            acpRAM[address] = data;
            if (!ACPIsRunning()) acpWrote[address] = 0;                             // It is being loaded.
            break;
        case ACP_RATE:      rate = data;break;
        case ACP_NMI:       if (!inReset) acpCPU.lines |= C02_LINE_NMI;break;
        case ACP_RESET:     inReset = true;tickAt = now + 256 * ACP_TIMES;break;
    }
}

/**
 * @brief      The counter has got to its end (perhaps several times).
 */
static void KEEPINRAM(_Tick)(void) {
    const int period = _Period();
    const bool isRunning = ACPIsRunning();
    if (isRunning) acpCPU.lines |= C02_LINE_IRQ;
    if (inReset) { inReset = false;_CoreReset();_SetBreak(); }
    if (latch != level) { level = latch;ACPOutput(level,tickAt); }
    if (period >= SHORTEST) tickAt += period;                                       // The next that isn't too soon
    else tickAt += (SHORTEST + period - 1) / period * period;
}

void KEEPINRAM(ACPRun)(int64_t until) {
    if (!(rate & 0x80) && !inReset && latch == level) {                             // It is off. Only the counter goes on.
        const int period = _Period();
        if (until > now) now = until;
        if (tickAt <= now) tickAt += ((now - tickAt) / period + 1) * period;
        return;
    }
    while (now < until && !broken) {
        const int64_t stop = (tickAt < until) ? tickAt : until;
        if (stop > now) {
            if (ACPIsRunning()) {
                now += _CoreExecute((int)(stop - now));
                if (acpCPU.breakHit) { acpCPU.breakHit = false;__atomic_store_n(&broken,true,__ATOMIC_RELEASE); }
            } else now = stop;
        }
        if (now >= tickAt) _Tick();
    }
}

void ACPStep(void) {
    if (!ACPIsRunning()) return;
    acpCPU.lines &= ~C02_LINE_BREAK;
    now += _CoreExecute(acpCPU.waiting && tickAt > now ? (int)(tickAt - now) : 1); // (WAI : until something wakes it)
    if (now >= tickAt) _Tick();
    _SetBreak();
}

void ACPContinue(void) { if (broken) { ACPStep();__atomic_store_n(&broken,false,__ATOMIC_RELEASE); } }
