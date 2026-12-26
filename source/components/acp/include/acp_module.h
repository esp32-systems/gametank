// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      acp_module.h
//      Purpose :   The GameTank's audio coprocessor, interface
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Times are in its own cycles : four to each of the main processor's.
//

#pragma once

#include <stdint.h>
#include <stdbool.h>
#include "cpu65c02.h"

#define ACP_RAM_SIZE    (4096)
#define ACP_TIMES       (4)

enum { ACP_RESET,ACP_NMI,ACP_RATE,ACP_MEMORY };                                     // What can be written

extern C02STATE acpCPU;
extern uint8_t acpRAM[ACP_RAM_SIZE];
extern uint8_t acpWrote[ACP_RAM_SIZE];                                             // 1 if it has written there itself, since it was loaded

void ACPInitialise(int64_t now);                                                    // Turned on
void ACPWrite(int what,uint16_t address,uint8_t data);                              // At the time that it has got to
void ACPRun(int64_t until);                                                         // It may go a few cycles past
void ACPStep(void);                                                                 // One instruction, for the debugger
int64_t ACPTime(void);                                                              // How far it has got
bool ACPIsRunning(void);                                                            // It is on, and isn't held in reset
uint8_t ACPRate(void);
void ACPOutput(uint8_t level,int64_t from);                                         // Supplied by the machine : the DAC has this from then
void ACPSetBreaks(int address,int address2);                                        // -1 for none
bool ACPIsBroken(void);                                                             // It is stopped there
void ACPContinue(void);
