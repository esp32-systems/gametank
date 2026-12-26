// *******************************************************************************************
//
//      Name :      second.c
//      Purpose :   The core again, as the sound processor has it.
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************

#include "cpu65c02.h"

extern uint8_t flatMemory[0x10000];
extern C02STATE second;

#define C02_CORE            second
#define C02_RESET           SecondReset
#define C02_EXECUTE         SecondExecute
#define C02_IRQ_PULSE
#define C02_IDLE
#define C02_READ(a)         (flatMemory[a])
#define C02_WRITE(a,d)      { flatMemory[a] = (d); }
#include "c02_execute.h"
