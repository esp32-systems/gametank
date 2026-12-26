// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      gametank_video.c
//      Purpose :   Turning rows into the picture, on core 1
//      Date :      26th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      The machine queues a copy of each row. A task on core 1 makes the display's lines from it. The PC does it at once. A row the
//      same as it was in the last frame isn't drawn. (The queue is from sam-coupe's sam_video.c.)
//
//      All 128 x 128 are shown 5 x 5. A television shows about 100 of the rows, 14 to 113, and those are 7 x 7. The sides
//      of the picture have the colour of its last pixel in each row, as the video circuit goes on with that : with them it is 4 : 3.
//

#include <string.h>
#include <stdlib.h>
#include "common_module.h"
#include "display_module.h"
#include "gametank_module.h"
#ifndef RUNTIME
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#endif

typedef struct { int scale,first,rows,side; } VIEW;                                 // The side is in the display's pixels.
static const VIEW views[2] = { { 5,0,MCH_ROWS,107 },{ 7,14,100,150 } };

static volatile bool redraw = true;                                                 // The next frame, all of it
static volatile int wanted = 0;
static const VIEW *view = &views[0];
static MCHLINE *seen;                                                               // What is on the display
static uint32_t colours[256];                                                       // As the display has them : blue, green, red

static void *_Allocate(int size) {
    #ifdef RUNTIME
    return calloc(1,size);
    #else
    return heap_caps_calloc(1,size,MALLOC_CAP_8BIT | MALLOC_CAP_SPIRAM);
    #endif
}

static void _MakeColours(void) {
    for (int i = 0;i < 256;i++) colours[i] = (gametankPalette[i][0] << 16) | (gametankPalette[i][1] << 8) | gametankPalette[i][2];
}

/**
 * @brief      4 pixels, 5 across : 15 words.
 */
static inline uint32_t *_Five(uint32_t *to,uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
    to[0] = a | (a << 24);to[1] = (a >> 8) | (a << 16);to[2] = (a >> 16) | (a << 8);
    to[3] = a | (b << 24);to[4] = (b >> 8) | (b << 16);to[5] = (b >> 16) | (b << 8);to[6] = b | (b << 24);
    to[7] = (b >> 8) | (c << 16);to[8] = (c >> 16) | (c << 8);to[9] = c | (c << 24);to[10] = (c >> 8) | (c << 16);
    to[11] = (c >> 16) | (d << 8);to[12] = d | (d << 24);to[13] = (d >> 8) | (d << 16);to[14] = (d >> 16) | (d << 8);
    return to + 15;
}

/**
 * @brief      4 pixels, 7 across : 21 words.
 */
static inline uint32_t *_Seven(uint32_t *to,uint32_t a,uint32_t b,uint32_t c,uint32_t d) {
    to[0] = a | (a << 24);to[1] = (a >> 8) | (a << 16);to[2] = (a >> 16) | (a << 8);
    to[3] = a | (a << 24);to[4] = (a >> 8) | (a << 16);to[5] = (a >> 16) | (b << 8);
    to[6] = b | (b << 24);to[7] = (b >> 8) | (b << 16);to[8] = (b >> 16) | (b << 8);
    to[9] = b | (b << 24);to[10] = (b >> 8) | (c << 16);to[11] = (c >> 16) | (c << 8);
    to[12] = c | (c << 24);to[13] = (c >> 8) | (c << 16);to[14] = (c >> 16) | (c << 8);to[15] = c | (d << 24);
    to[16] = (d >> 8) | (d << 16);to[17] = (d >> 16) | (d << 8);
    to[18] = d | (d << 24);to[19] = (d >> 8) | (d << 16);to[20] = (d >> 16) | (d << 8);
    return to + 21;
}

/**
 * @brief      Draw a row, if it isn't what is there already.
 */
static void KEEPINRAM(_Do)(const MCHLINE *l) {
    static bool all = false;
    if (l->row == 0) { all = redraw;redraw = false;view = &views[wanted]; }
    if (!all && memcmp(&seen[l->row],l,sizeof(MCHLINE)) == 0) return;
    memcpy(&seen[l->row],l,sizeof(MCHLINE));
    const VIEW *v = view;
    const int row = (int)l->row - v->first;
    if (row < 0 || row >= v->rows) return;
    uint8_t *buffer = DSPRowBuffer();
    const int left = (DSP_WIDTH - MCH_WIDTH * v->scale) / 2,from = left - v->side;
    uint32_t *to = (uint32_t *)(buffer + left * DSP_BYTES_PER_PIXEL);               // (Both views start on a word.)
    if (v->scale == 5) for (int x = 0;x < MCH_WIDTH;x += 4) to = _Five(to,colours[l->pixels[x]],colours[l->pixels[x + 1]],colours[l->pixels[x + 2]],colours[l->pixels[x + 3]]);
    else for (int x = 0;x < MCH_WIDTH;x += 4) to = _Seven(to,colours[l->pixels[x]],colours[l->pixels[x + 1]],colours[l->pixels[x + 2]],colours[l->pixels[x + 3]]);
    const uint32_t edge = colours[l->pixels[MCH_WIDTH - 1]];
    uint8_t *p = buffer + from * DSP_BYTES_PER_PIXEL,*q = buffer + (DSP_WIDTH - left) * DSP_BYTES_PER_PIXEL;
    for (int i = 0;i < v->side;i++) { *p++ = edge;*p++ = edge >> 8;*p++ = edge >> 16;*q++ = edge;*q++ = edge >> 8;*q++ = edge >> 16; }
    DSPRowOutput(buffer,from * DSP_BYTES_PER_PIXEL,(DSP_WIDTH - 2 * from) * DSP_BYTES_PER_PIXEL,(DSP_HEIGHT - v->rows * v->scale) / 2 + row * v->scale,v->scale);
}

// *******************************************************************************************
//
//                                          The queue
//
// *******************************************************************************************

#ifdef RUNTIME

static bool _QueueInitialise(void) { return true; }
void VIDLine(const MCHLINE *l) { _Do(l); }
bool VIDReady(void) { return true; }
void VIDFlush(void) { }

#else

#define JOBS            (256)                                                       // More than a frame, and a power of 2
#define WAKE_AT         (8)                                                         // Waking the task costs more than queueing.
#define VIDEO_CORE      (1)
#define VIDEO_PRIORITY  (4)                                                         // Below the sound's and USB's, above the sound processor's

static MCHLINE *jobs;
static uint32_t added = 0,taken = 0;                                                // Ever
static bool sleeping = false;
static TaskHandle_t task = NULL;

#define GET(v)      __atomic_load_n(&(v),__ATOMIC_SEQ_CST)
#define SET(v,n)    __atomic_store_n(&(v),n,__ATOMIC_SEQ_CST)

static void KEEPINRAM(_Task)(void *arg) {
    while (true) {
        while (taken != GET(added)) { _Do(&jobs[taken % JOBS]);SET(taken,taken + 1); }
        SET(sleeping,true);                                                         // None : sleep, unless one came just now
        if (taken == GET(added)) ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        SET(sleeping,false);
    }
}

static void KEEPINRAM(_Wake)(void) { if (GET(sleeping)) xTaskNotifyGive(task); }

void KEEPINRAM(VIDLine)(const MCHLINE *l) {
    if (added - GET(taken) >= JOBS) { _Wake();while (added - GET(taken) >= JOBS) { } }
    memcpy(&jobs[added % JOBS],l,sizeof(MCHLINE));
    SET(added,added + 1);
    if (l->row == MCH_ROWS - 1 || added - GET(taken) >= WAKE_AT) _Wake();
}

bool KEEPINRAM(VIDReady)(void) { return GET(taken) == GET(added); }

/**
 * @brief      Wait until everything queued is drawn, as the frame buffer is wanted.
 */
void VIDFlush(void) {
    if (xTaskGetCurrentTaskHandle() == task) return;                                // (It is the drawing that wants it.)
    _Wake();
    while (!VIDReady()) vTaskDelay(1);
}

static bool _QueueInitialise(void) {
    jobs = _Allocate(JOBS * sizeof(MCHLINE));
    if (jobs == NULL) return false;
    xTaskCreatePinnedToCore(_Task,"video",4096,NULL,VIDEO_PRIORITY,&task,VIDEO_CORE);
    DSPSetWait(VIDFlush);
    return true;
}

#endif

bool VIDInitialise(void) {
    seen = _Allocate(MCH_ROWS * sizeof(MCHLINE));
    _MakeColours();
    return seen != NULL && _QueueInitialise();
}

void VIDRedraw(void) { redraw = true; }
int VIDGetTelevision(void) { return wanted; }
void VIDSetTelevision(int on) {
    if (on == wanted) return;
    wanted = on;redraw = true;
    if (DSPGetFrameBuffer() != NULL) { DSPFillRect(0,0,DSP_WIDTH,DSP_HEIGHT,0);DSPFlush(0,DSP_HEIGHT); } // They aren't as large as each other.
}
