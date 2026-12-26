// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      blitter_module.h
//      Purpose :   The GameTank's blitter, interface
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#include <stdint.h>
#include <stdbool.h>

#define BLT_PAGE        (0x4000)                                                    // A framebuffer page, 128 x 128
#define BLT_FRAMES      (2 * BLT_PAGE)
#define BLT_SPRITES     (8 * 4 * BLT_PAGE)                                          // 8 pages of 256 x 256

enum { BLT_VX,BLT_VY,BLT_GX,BLT_GY,BLT_WIDTH,BLT_HEIGHT,BLT_START,BLT_COLOUR };     // Its registers

//
//      The flags ($2007) and the banking register ($2005) : the bits that it uses.
//
#define FLAG_BLITTER    (0x01)                                                      // The CPU has its registers, and it may write
#define FLAG_FILL       (0x08)                                                      // The colour, not the sprites
#define FLAG_LONG       (0x10)                                                      // 0 : a sprite repeats every 16 pixels
#define FLAG_IRQ        (0x40)                                                      // Interrupt when it is done
#define FLAG_OPAQUE     (0x80)                                                      // 0 : colour 0 isn't drawn
#define BANK_SPRITES    (0x07)                                                      // The sprites' page
#define BANK_FRAME      (0x08)                                                      // The framebuffer page drawn in
#define BANK_CLIP_X     (0x10)                                                      // 128 to 255 are outside it : 0, they are on the other side
#define BANK_CLIP_Y     (0x20)

void BLTInitialise(uint8_t *frames,uint8_t *sprites);                               // Its memories
void BLTReset(void);
void BLTRun(int64_t now);                                                           // Do what it has done by then
void BLTSetMode(uint8_t flags,uint8_t banks);                                       // After BLTRun()
void BLTWrite(int reg,uint8_t data,int64_t now);
bool BLTIsBusy(void);                                                               // As it was at the last BLTRun()
int64_t BLTDoneAt(void);                                                            // When it will be, if it is busy
bool BLTInterrupt(void);                                                            // It has finished, and that is wanted
int BLTQuadrant(void);                                                              // Which 128 x 128 of the sprites the CPU sees, 0-3
uint8_t BLTRegister(int reg);                                                       // What was written, for the debugger
