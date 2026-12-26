// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      harness.c
//      Purpose :   Runs Klaus Dormann's 6502 functional test and 65C02 extended opcodes
//                  test on the 65C02 core, as the main processor has it and as the sound
//                  processor does : each must end on its success trap. Prints the speed.
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cpu65c02.h"

static uint8_t image[0x10000];
uint8_t flatMemory[0x10000];
C02STATE second;
void SecondReset(void);                                                             // second.c
int SecondExecute(int cycles);

#define C02_READ(a)         (flatMemory[a])
#define C02_WRITE(a,d)      { flatMemory[a] = (d); }
#include "c02_execute.h"

typedef struct {
    const char *file;
    uint16_t success;                                                               // Its "jmp *" when passed
} TEST;

static const TEST tests[] = {
    { "6502_functional_test.bin",0x3469 },
    { "65C02_extended_opcodes_test.bin",0x24F1 },
};

static double _Now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static bool _IsTrap(uint16_t pc) {                                                  // A JMP or a branch to itself
    const uint8_t op = flatMemory[pc];
    if (op == 0x4C) return (flatMemory[pc + 1] | (flatMemory[pc + 2] << 8)) == pc;
    return ((op & 0x1F) == 0x10 || op == 0x80) && flatMemory[pc + 1] == 0xFE;
}

static bool _Run(const char *dir,const TEST *t,C02STATE *cpu,void (*reset)(void),int (*execute)(int),const char *name) {
    char path[512];
    snprintf(path,sizeof(path),"%s/%s",dir,t->file);
    FILE *f = fopen(path,"rb");
    if (f == NULL) { printf("Can't open %s\n",path);return false; }
    const size_t n = fread(image,1,sizeof(image),f);
    fclose(f);
    if (n != sizeof(image)) { printf("%s is not 64K\n",path);return false; }
    memcpy(flatMemory,image,sizeof(image));
    reset();
    cpu->pc = 0x0400;                                                               // The tests start here.
    const double from = _Now();
    while (cpu->totalCycles < 2000000000ull) {                                      // (Not for ever.)
        execute(10000);
        const uint16_t pc = cpu->pc;
        if (_IsTrap(pc)) { execute(1);if (cpu->pc == pc) break; }
    }
    const double s = _Now() - from;
    const bool ok = cpu->pc == t->success;
    printf("%-34s %-7s %s at $%04X : %10llu cycles, %.3fs, %.1f MHz\n",t->file,name,
                ok ? "passed" : "FAILED",cpu->pc,(unsigned long long)cpu->totalCycles,s,cpu->totalCycles / s / 1e6);
    return ok;
}

int main(int argc,char *argv[]) {
    if (argc != 2) { printf("harness <directory of the test binaries>\n");return 1; }
    bool ok = true;
    for (int i = 0;i < 2;i++) {
        ok &= _Run(argv[1],&tests[i],&c02,C02Reset,C02Execute,"main");
        ok &= _Run(argv[1],&tests[i],&second,SecondReset,SecondExecute,"sound");
    }
    printf(ok ? "All passed.\n" : "FAILED.\n");
    return ok ? 0 : 1;
}
