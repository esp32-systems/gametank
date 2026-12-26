// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gametank_module.h
//      Purpose :   The GameTank, interface
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once

#ifndef RUNTIME
#include "sdkconfig.h"
#endif
#include <stdint.h>
#include <stdbool.h>
#include "cpu65c02.h"

#define MCH_CLOCK       (3579545)                                                   // The main processor's cycles a second
#define MCH_LINE        (227)                                                       // In a line
#define MCH_LINES       (262)                                                       // In a frame
#define MCH_FRAME       (MCH_LINE * MCH_LINES)
#define MCH_FRAME_US    ((int)((int64_t)MCH_FRAME * 1000000 / MCH_CLOCK))
#define MCH_FIRST       (16)                                                        // The line that the picture starts on. Each row is on two
#define MCH_WIDTH       (128)
#define MCH_ROWS        (128)                                                       // Of the framebuffer. The television gets as far as 122
#define MCH_MAX_SPEED   (16)
#define MCH_MOST_TIMES  (16)                                                        // Turbo

typedef struct {                                                                    // A row to be drawn
    uint32_t row;
    uint8_t pixels[MCH_WIDTH];
} MCHLINE;

typedef struct {
    uint64_t cycles,busy;                                                           // The processor's, and microseconds
    uint32_t frames,drawn;
    int outOfStep;                                                                  // With the display, microseconds. -1 : not kept
} MCHSTATISTICS;

//      gametank_machine.c
bool MCHInitialise(void);                                                           // false if there isn't enough memory
void MCHReset(void);                                                                // Turn it off, and on
void MCHSetTurbo(int on);                                                           // The processor has all the time there is
int MCHGetTurbo(void);
void MCHAdjustTurbo(int taken,int most);                                            // After a frame, microseconds
void MCHRunFrame(bool draw);
int64_t MCHClock(void);                                                             // Cycles since it was made
uint8_t MCHPeek(uint16_t address);                                                  // As the processor sees it, with no effects
void MCHPoke(uint16_t address,uint8_t data);
void MCHCartridgeMoved(void);                                                       // It has another bank
//      gametank_cartridge.c
enum { CART_NONE,CART_EEPROM,CART_FLASH,CART_BATTERY };
#define CART_BANK       (0x4000)
typedef struct {
    int kind;
    const uint8_t *banks[2];                                                        // What is at 8000 and C000
    bool isReadSlowly,isWritten;                                                    // CARRead() is needed ; CARWrite() is
} CARTRIDGE;
extern CARTRIDGE cartridge;
bool CARInitialise(void);
bool CARInsert(const char *name);                                                   // On the storage. Then reset it
bool CARInsertData(const char *name,const uint8_t *data,int size);
const char *CARWhere(void);                                                         // Its name, or ""
void CARReset(void);
uint8_t CARRead(uint16_t address);
void CARWrite(uint16_t address,uint8_t data);
void CARPort(uint8_t pins);                                                         // The VIA's port A : its bank is sent by that
int CARBank(void);
uint8_t CARPeek(int bank,uint16_t offset);                                          // Any 16K of it, for the debugger
int CARBanks(void);
void CARUpdate(void);                                                               // Each frame : saves, when it has been quiet
bool CARSave(void);                                                                 // Now, if there is anything to save
//      gametank_run.c
bool MCHUpdate(void);                                                               // Run a frame, if it is time for one
void MCHSetSpeed(int times);                                                        // 0 is flat out
int MCHGetSpeed(void);
void MCHPause(bool on);
bool MCHIsPaused(void);
void MCHRunFrames(uint32_t frames);                                                 // Then pause
uint32_t MCHFramesLeft(void);
void MCHDrawNextFrame(void);
MCHSTATISTICS *MCHGetStatistics(void);
//      gametank_video.c
extern const uint8_t gametankPalette[256][3];                                       // gametank_palette.c
bool VIDInitialise(void);
bool VIDReady(void);                                                                // The last frame has all been drawn
void VIDFlush(void);                                                                // Wait until it has
void VIDRedraw(void);                                                               // All of the next
void VIDLine(const MCHLINE *l);
void VIDSetTelevision(int on);                                                      // Only what a television shows, and larger
int VIDGetTelevision(void);
//      gametank_sound.c
bool AUDInitialise(int sampleRate);
void AUDReset(int64_t now);                                                         // These times are the main processor's
void AUDWrite(int what,uint16_t address,uint8_t data,int64_t now);                  // To the sound processor : ACP_xxx
uint8_t AUDRead(uint16_t address,int64_t now);                                      // Its memory
void AUDAdvance(int64_t now);                                                       // It can go as far as this
void AUDCatchUp(void);                                                              // Wait until it has
void AUDFill(int16_t *stereo,int frames);
int AUDTake(int16_t *stereo,int most);                                              // All there is, for -samples
//      gametank_pads.c
enum { PAD_LEFT = 1,PAD_RIGHT = 2,PAD_UP = 4,PAD_DOWN = 8,PAD_A = 16,PAD_B = 32,PAD_C = 64,PAD_START = 128 };
#define PAD_LAYOUTS     (3)
void PADReset(void);
void PADUpdate(void);                                                               // Once a frame
uint8_t PADRead(int port);                                                          // As the processor does : the next is the other half
void PADSetGamepad(int n,uint8_t buttons);                                          // From a gamepad : PAD_xxx
void PADHold(int n,uint8_t buttons);                                                // From control.py, and -press
void PADSetKeys(int layout);                                                        // Whose the keys are
int PADGetKeys(void);
const char *PADKeysName(int layout);
