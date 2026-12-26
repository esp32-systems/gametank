// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      flash_module.h
//      Purpose :   The cartridge's flash memory, an M29F160, interface
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define FLS_SIZE        (2 * 1024 * 1024)
#define FLS_BLOCK       (4096)                                                      // What is kept, if some of it changed
#define FLS_BLOCKS      (FLS_SIZE / FLS_BLOCK)

void FLSInitialise(uint8_t *memory);                                                // Its 2M. None has changed
void FLSWrite(uint32_t address,uint8_t data);                                       // As the CPU does
uint8_t FLSRead(uint32_t address);
bool FLSIsReading(void);                                                            // It reads as memory, so FLSRead() isn't needed
bool FLSHasChanged(int block);                                                      // From what is in the cartridge's file
void FLSSetChanged(int block);
bool FLSWasWritten(void);                                                           // Since the last time this was asked
