#pragma once
#include <stdint.h>
enum { VIEW_W = 1280, VIEW_H = 960 };
extern int view_detail;        /* 1: the game's own size; 2: twice as many pixels each way */
int view_compose(const uint32_t* pic, int w, int h, uint32_t* out);
extern int view_smooth;        /* a race drawn 60 times a second, not 30 */
extern int view_check;         /* a test: what of the program's memory do these two change? */
void view_race_frame(void (*lifted)(void), double t);     /* t: seconds, any clock */
void view_idle(double t);
