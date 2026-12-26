// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gametank_cartridge.c
//      Purpose :   The cartridge, and keeping what it saves
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      There are these, which are known by their size :
//
//          Up to 32K       An EEPROM. Its end is at FFFF, and a smaller one is there several times
//          2M              Flash, as 128 banks of 16K. C000 has the last, and 8000 any
//          2M, with SAVE   The same, with 32K of RAM and a battery. (SAVE is 16 bytes from the end.)
//
//      The bank is sent a bit at a time by the VIA's port A : bit 0 is a clock, bit 1 the data, and bit 2 makes the 8 bits that
//      were sent the bank. Bit 7 of it is 0 for the RAM, and then bit 6 is which half.
//
//      What it saves is in a file beside it. The RAM's is all of it, .sav, as the author's emulator has. The flash's is
//      .flash, which has only the 4K blocks that have changed :
//
//          "GTFLASH1", the check (CRC-32) of the cartridge that it belongs to, then for each block its number and its 4096 bytes.
//          (Numbers are 4 bytes, the low one first.)
//

#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "storage_module.h"
#include "flash_module.h"
#include "gametank_module.h"
#ifndef RUNTIME
#include "esp_heap_caps.h"
#endif

#define EEPROM_SIZE     (0x8000)
#define RAM_SIZE        (0x8000)
#define QUIET_FRAMES    (60)                                                        // After the last thing written, before it is saved
#define PIN_CLOCK       (0x01)
#define PIN_DATA        (0x02)
#define PIN_LATCH       (0x04)
#define LAST_BANK       (127)
#define READ_SIZE       (65536)

static const char identity[8] = "GTFLASH1";

CARTRIDGE cartridge = { CART_NONE,{ NULL,NULL },false,false };
static uint8_t *memory = NULL,*ram = NULL;                                          // Its 2M (or 32K), and the battery's RAM
static char where[FS_MAXFILENAMESIZE+1] = "";
static uint32_t check = 0;
static uint8_t bank = 0,shifter = 0,pins = 0xFF;
static bool isRAMChanged = false,isToSave = false;
static int quietFor = 0;

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return malloc(size);
    #else
    return heap_caps_malloc(size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

bool CARInitialise(void) {
    memory = _Allocate(FLS_SIZE);ram = _Allocate(RAM_SIZE);
    return memory != NULL && ram != NULL;
}

const char *CARWhere(void) { return where; }
int CARBank(void) { return bank; }
int CARBanks(void) { return (cartridge.kind == CART_NONE) ? 0 : (cartridge.kind == CART_EEPROM) ? 2 : 128; }
uint8_t CARPeek(int n,uint16_t offset) { return memory[n * CART_BANK + (offset & (CART_BANK - 1))]; }

static uint32_t _Check(const uint8_t *data,int size) {
    uint32_t crc = 0xFFFFFFFF,table[16];
    for (uint32_t i = 0;i < 16;i++) { table[i] = i;for (int b = 0;b < 4;b++) table[i] = (table[i] >> 1) ^ ((table[i] & 1) ? 0xEDB88320 : 0); }
    for (int i = 0;i < size;i++) { crc ^= data[i];crc = (crc >> 4) ^ table[crc & 15];crc = (crc >> 4) ^ table[crc & 15]; }
    return ~crc;
}

// *******************************************************************************************
//
//                                   What the processor sees
//
// *******************************************************************************************

static void _SetMap(void) {
    CARTRIDGE *c = &cartridge;
    c->isReadSlowly = c->isWritten = false;
    c->banks[0] = c->banks[1] = NULL;
    if (c->kind == CART_EEPROM) { c->banks[0] = memory;c->banks[1] = memory + CART_BANK; }
    if (c->kind == CART_FLASH || c->kind == CART_BATTERY) {
        const bool isRAM = c->kind == CART_BATTERY && !(bank & 0x80);
        c->banks[0] = isRAM ? ram + ((bank & 0x40) ? CART_BANK : 0) : memory + (bank & 0x7F) * CART_BANK;
        c->banks[1] = memory + LAST_BANK * CART_BANK;
        c->isWritten = true;
        c->isReadSlowly = !FLSIsReading();
    }
    MCHCartridgeMoved();
}

/**
 * @brief      It has been turned off and on. Its bank could be anything : this one shows a program that forgets to choose.
 */
void CARReset(void) { bank = 0x80;shifter = 0;pins = 0xFF;_SetMap(); }

static uint32_t _Address(uint16_t address) { return ((address & 0x4000) ? LAST_BANK : (bank & 0x7F)) * CART_BANK + (address & (CART_BANK - 1)); }

uint8_t CARRead(uint16_t address) {
    if (cartridge.kind == CART_BATTERY && !(address & 0x4000) && !(bank & 0x80)) return cartridge.banks[0][address & (CART_BANK - 1)];
    return FLSRead(_Address(address));
}

void CARWrite(uint16_t address,uint8_t data) {
    if (cartridge.kind == CART_BATTERY && !(address & 0x4000) && !(bank & 0x80)) {
        ram[((bank & 0x40) ? CART_BANK : 0) + (address & (CART_BANK - 1))] = data;
        isRAMChanged = true;
        return;
    }
    const bool was = FLSIsReading();
    FLSWrite(_Address(address),data);
    if (FLSIsReading() != was) _SetMap();
}

void CARPort(uint8_t now) {
    const uint8_t rising = now & ~pins;
    if (rising & PIN_LATCH) {
        const uint8_t newBank = (cartridge.kind == CART_BATTERY) ? shifter : shifter | 0x80;
        if (newBank != bank) { bank = newBank;_SetMap(); }
    }
    if (rising & PIN_CLOCK) shifter = (shifter << 1) | ((pins & PIN_DATA) ? 1 : 0); // The data was there before the clock.
    pins = now;
}

// *******************************************************************************************
//
//                                          Its files
//
// *******************************************************************************************

/**
 * @brief      The name of what it saves : as the cartridge's, with another ending.
 */
static bool _SaveName(char *name,const char *ending) {
    strcpy(name,where);
    char *dot = strrchr(name,'.'),*slash = strrchr(name,'/');
    if (dot != NULL && (slash == NULL || dot > slash)) *dot = '\0';
    if (where[0] == '\0' || strlen(name) + strlen(ending) > FS_MAXFILENAMESIZE) return false;
    strcat(name,ending);
    return STGIsAvailable();
}

static uint32_t _Number(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static void _SetNumber(uint8_t *p,uint32_t n) { for (int i = 0;i < 4;i++) p[i] = n >> (i * 8); }

static void _ReadSaved(void) {
    char name[FS_MAXFILENAMESIZE+1];
    uint8_t header[12];
    if (cartridge.kind == CART_BATTERY) {
        const int32_t h = _SaveName(name,".sav") ? FSOpenMode(name,FSMODE_READ) : -1;
        if (h < 0) return;
        if (FSRead(h,ram,RAM_SIZE) != RAM_SIZE) LOG("%s isn't all there",name);
        FSClose(h);
    } else if (cartridge.kind == CART_FLASH) {
        const int32_t h = _SaveName(name,".flash") ? FSOpenMode(name,FSMODE_READ) : -1;
        if (h < 0) return;
        if (FSRead(h,header,12) != 12 || memcmp(header,identity,8) != 0 || _Number(header + 8) != check) LOG("%s is for another version of it, so it isn't used",name);
        else while (FSRead(h,header,4) == 4) {
            const uint32_t block = _Number(header);
            if (block >= FLS_BLOCKS || FSRead(h,memory + block * FLS_BLOCK,FLS_BLOCK) != FLS_BLOCK) { LOG("%s isn't all there",name);break; }
            FLSSetChanged(block);
        }
        FSClose(h);
    }
}

static bool _WriteFlash(int32_t h) {
    uint8_t header[12];
    memcpy(header,identity,8);_SetNumber(header + 8,check);
    bool ok = FSWrite(h,header,12) == 12;
    for (int b = 0;b < FLS_BLOCKS && ok;b++) {
        if (!FLSHasChanged(b)) continue;
        _SetNumber(header,b);
        ok = FSWrite(h,header,4) == 4 && FSWrite(h,memory + b * FLS_BLOCK,FLS_BLOCK) == FLS_BLOCK;
    }
    return ok;
}

bool CARSave(void) {
    char name[FS_MAXFILENAMESIZE+1];
    if (FLSWasWritten() || isRAMChanged) isToSave = true;
    if (!isToSave) return true;
    isToSave = isRAMChanged = false;
    const bool isRAM = cartridge.kind == CART_BATTERY;
    const int32_t h = _SaveName(name,isRAM ? ".sav" : ".flash") ? FSOpenMode(name,FSMODE_WRITE | FSMODE_CREATE) : -1;
    if (h < 0) { LOG("What it saved can't be kept");return false; }
    STGLoading();                                                                   // Flash the LED
    const bool ok = isRAM ? FSWrite(h,ram,RAM_SIZE) == RAM_SIZE : _WriteFlash(h);
    if (FSClose(h) < 0 || !ok) { LOG("%s can't be written",name);return false; }
    LOG("%s is saved",name);
    return true;
}

void CARUpdate(void) {
    if (FLSWasWritten() || isRAMChanged) { isRAMChanged = false;isToSave = true;quietFor = 0;return; }
    if (isToSave && ++quietFor >= QUIET_FRAMES) CARSave();
}

/**
 * @brief      It is in "memory" : see what it is.
 */
static bool _Accept(const char *name,int size) {
    if (size <= EEPROM_SIZE) {
        for (int n = size;n < EEPROM_SIZE;n *= 2) memcpy(memory + n,memory,n);
        cartridge.kind = CART_EEPROM;
    } else cartridge.kind = (memcmp(memory + FLS_SIZE - 16,"SAVE",4) == 0) ? CART_BATTERY : CART_FLASH;
    snprintf(where,sizeof(where),"%s",name);
    check = _Check(memory,size);
    FLSInitialise(memory);
    memset(ram,0,RAM_SIZE);
    _ReadSaved();
    CARReset();
    return true;
}

static void _Remove(void) { CARSave();cartridge.kind = CART_NONE;where[0] = '\0';isToSave = isRAMChanged = false;FLSInitialise(memory);CARReset(); }

static bool _IsSize(int size) { return size == 0x2000 || size == 0x4000 || size == EEPROM_SIZE || size == FLS_SIZE; }

bool CARInsertData(const char *name,const uint8_t *data,int size) {
    if (!_IsSize(size)) return false;
    _Remove();
    memcpy(memory,data,size);
    return _Accept(name,size);
}

bool CARInsert(const char *name) {
    if (name[0] == '\0') { _Remove();return true; }
    const int32_t h = FSOpenMode((char *)name,FSMODE_READ);
    if (h < 0) return false;
    const int32_t size = FSSize(h);
    bool ok = _IsSize(size);
    if (ok) {
        _Remove();
        for (int32_t at = 0;at < size && ok;at += READ_SIZE) {
            const int32_t count = (size - at < READ_SIZE) ? size - at : READ_SIZE;
            STGLoading();                                                           // Flash the LED
            ok = FSRead(h,memory + at,count) == count;
        }
    }
    FSClose(h);
    return ok && _Accept(name,size);
}
