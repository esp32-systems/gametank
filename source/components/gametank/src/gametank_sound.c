// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gametank_sound.c
//      Purpose :   Running the sound processor beside the main one, and its DAC
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      On the board the sound processor has its own task, on core 1. What the main one writes to it goes in a queue, with the time, and
//      AUDAdvance() says how far it can go. The PC does the same without a task or a queue, at once.
//
//      Games read its memory hundreds of times a frame, as they change what they wrote there before, and waiting for it each time takes
//      too long. So there is a copy of what the main one wrote, and that is what is read, unless the sound processor has written
//      to that byte itself. Then it is waited for.
//
//      What the DAC has is made into samples as it goes, each the average over its time, and they wait in a ring for AUDFill(). That is
//      called by the sound's own task, and makes samples slightly shorter or longer to keep the ring about as full as it should be.
//

#include <stdlib.h>
#include <string.h>
#include "common_module.h"
#include "acp_module.h"
#include "gametank_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

#define RING            (16384)                                                     // Samples, a power of 2
#define BEHIND_MS       (40)                                                        // More than a frame and a block
#define MOST_MS         (130)                                                       // Any more, and miss some out
#define LEVEL           (180)                                                       // For each of the DAC's 256
#define PART_BITS       (12)                                                        // Of a sound processor's cycle, when a sample ends
#define MOST_CHANGE     (0.015f)

#define GET(v)          __atomic_load_n(&(v),__ATOMIC_ACQUIRE)
#define SET(v,n)        __atomic_store_n(&(v),n,__ATOMIC_RELEASE)

static int16_t *ring = NULL;
static uint32_t in = 0,out = 0;                                                     // Ever
static int rate = 48000;
static uint32_t sampleParts = 0;                                                    // How long a sample is

// *******************************************************************************************
//
//                                  From the DAC to samples
//
// *******************************************************************************************

static int32_t level = 0;                                                           // The DAC's
static int64_t levelFrom = 0;                                                       // It is in the sample as far as this. In parts
static int64_t sampleEnd = 0;
static int64_t area = 0;                                                            // Of the sample so far

static void KEEPINRAM(_AddSample)(int32_t s) {
    if (ring == NULL || in - GET(out) >= RING) return;                              // (Full : it is running flat out.)
    ring[in % RING] = s;
    SET(in,in + 1);
}

static void KEEPINRAM(_Samples)(int64_t until) {
    const int64_t end = until << PART_BITS;
    const uint32_t length = GET(sampleParts);
    while (sampleEnd <= end) {
        area += level * (sampleEnd - levelFrom);
        _AddSample((int32_t)(area / length));
        area = 0;levelFrom = sampleEnd;sampleEnd += length;
    }
    area += level * (end - levelFrom);levelFrom = end;
}

void KEEPINRAM(ACPOutput)(uint8_t data,int64_t from) {
    if ((from << PART_BITS) > levelFrom) _Samples(from);
    level = ((int)data - 128) * LEVEL;
}

static uint32_t _Length(float change) { return (float)MCH_CLOCK * ACP_TIMES * (1 << PART_BITS) / rate * (1.0f + change); }

static void _StartSamples(int64_t now) { levelFrom = now << PART_BITS;sampleEnd = levelFrom + sampleParts;area = 0; }

/**
 * @brief      A sample to be heard : nothing below about 15Hz, so what the DAC rests at doesn't matter.
 */
static inline int16_t _Steady(int16_t sample) {
    static float steady = -128.0f * LEVEL;                                          // The DAC starts at 0.
    steady += (sample - steady) * 0.002f;
    const float s = sample - steady;
    return (s > 32000.0f) ? 32000 : (s < -32000.0f) ? -32000 : s;
}

int AUDTake(int16_t *stereo,int most) {
    int count = 0;
    for (;count < most && out != GET(in);count++) {
        stereo[0] = stereo[1] = _Steady(ring[out % RING]);stereo += 2;
        SET(out,out + 1);
    }
    return count;
}

void AUDFill(int16_t *stereo,int frames) {
    static float average = 0.0f;
    static int16_t last = 0;
    static bool isWaiting = true;
    const int usual = rate * BEHIND_MS / 1000;
    const int ready = GET(in) - out;
    if (ready > rate * MOST_MS / 1000) { SET(out,out + ready - usual);average = usual; } // Faster than real
    if (isWaiting && ready >= usual) { isWaiting = false;average = usual; }
    average += ((float)ready - average) * 0.02f;
    float change = (average - usual) / usual * MOST_CHANGE * 2;
    change = (change > MOST_CHANGE) ? MOST_CHANGE : (change < -MOST_CHANGE) ? -MOST_CHANGE : change;
    SET(sampleParts,_Length(change));
    for (;frames > 0;frames--) {
        if (out == GET(in)) isWaiting = true;
        if (!isWaiting) { last = ring[out % RING];SET(out,out + 1); }               // (Stopped : the same goes on.)
        const int16_t v = _Steady(last);
        *stereo++ = v;*stereo++ = v;
    }
}

// *******************************************************************************************
//
//                                  Beside the main processor
//
// *******************************************************************************************

#ifdef RUNTIME

static bool _QueueInitialise(void) { return true; }
void AUDAdvance(int64_t now) { ACPRun(now * ACP_TIMES);_Samples(ACPTime()); }
void AUDCatchUp(void) { }
uint8_t AUDRead(uint16_t address,int64_t now) { ACPRun(now * ACP_TIMES);return acpRAM[address]; }
void AUDWrite(int what,uint16_t address,uint8_t data,int64_t now) { ACPRun(now * ACP_TIMES);ACPWrite(what,address,data); }

#else

#define EVENTS          (4096)                                                      // A power of 2
#define SOUND_CORE      (1)
#define SOUND_PRIORITY  (3)                                                         // Below drawing, which mostly waits. It can be late, and that can't
#define WAKE_CYCLES     (MCH_LINE * 16)                                             // Waking it costs more than going on.

typedef struct { int64_t time;uint16_t address;uint8_t what,data; } EVENT;

static EVENT *events;
static uint32_t eventsIn = 0,eventsOut = 0;                                         // Ever
static uint32_t reached = 0;                                                        // How far the main one has got. (32 bits, so that
static uint32_t done = 0;                                                           // both cores can use it.) How far this has
static int64_t reachedAll = 0,wokenAt = 0;
static bool sleeping = false;
static TaskHandle_t task = NULL;
static uint8_t copy[ACP_RAM_SIZE];                                                 // What the main processor wrote

static void KEEPINRAM(_Work)(void) {
    static int64_t mainTime = 0;                                                    // "reached", as 64 bits
    while (true) {
        const uint32_t to = GET(reached);
        const bool isEvent = eventsOut != GET(eventsIn);
        const EVENT *e = &events[eventsOut % EVENTS];
        if (isEvent) {
            if (!ACPIsBroken()) ACPRun(e->time * ACP_TIMES);
            ACPWrite(e->what,e->address,e->data);
            SET(eventsOut,eventsOut + 1);
            continue;
        }
        if (to == done) return;
        mainTime += (int32_t)(to - (uint32_t)mainTime);
        ACPRun(mainTime * ACP_TIMES);
        _Samples(ACPTime());
        if (eventsOut == GET(eventsIn)) SET(done,to);                               // (Or something came for before then : again)
    }
}

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        _Work();
        SET(sleeping,true);
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        if (GET(reached) == done && eventsOut == GET(eventsIn)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static void KEEPINRAM(_Wake)(void) {
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    if (GET(sleeping)) xTaskNotifyGive(task);
}

void KEEPINRAM(AUDAdvance)(int64_t now) {
    reachedAll = now;
    SET(reached,(uint32_t)now);
    if (now - wokenAt >= WAKE_CYCLES) { wokenAt = now;_Wake(); }
}

void KEEPINRAM(AUDCatchUp)(void) {
    _Wake();
    while (GET(done) != (uint32_t)reachedAll || GET(eventsOut) != eventsIn) { }
}

void KEEPINRAM(AUDWrite)(int what,uint16_t address,uint8_t data,int64_t now) {
    if (eventsIn - GET(eventsOut) >= EVENTS) { _Wake();while (eventsIn - GET(eventsOut) >= EVENTS) { } }
    events[eventsIn % EVENTS] = (EVENT){ now,address,what,data };
    SET(eventsIn,eventsIn + 1);
    if (what == ACP_MEMORY) copy[address & (ACP_RAM_SIZE - 1)] = data;
}

uint8_t KEEPINRAM(AUDRead)(uint16_t address,int64_t now) {
    if (GET(acpWrote[address])) { AUDAdvance(now);AUDCatchUp();return acpRAM[address]; }
    return copy[address];
}

static bool _QueueInitialise(void) {
    events = heap_caps_malloc(EVENTS * sizeof(EVENT),MALLOC_CAP_SPIRAM);
    if (events == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"acp",4096,NULL,SOUND_PRIORITY,&task,SOUND_CORE);
    return true;
}

#endif

bool AUDInitialise(int sampleRate) {
    #ifdef RUNTIME
    ring = malloc(RING * sizeof(int16_t));
    #else
    ring = heap_caps_malloc(RING * sizeof(int16_t),MALLOC_CAP_SPIRAM);
    #endif
    rate = sampleRate;sampleParts = _Length(0.0f);
    return ring != NULL && _QueueInitialise();
}

void AUDReset(int64_t now) {
    AUDAdvance(now);AUDCatchUp();                                                   // So it is doing nothing
    ACPInitialise(now * ACP_TIMES);
    #ifndef RUNTIME
    memset(copy,0,sizeof(copy));
    #endif
    _StartSamples(ACPTime());
}
