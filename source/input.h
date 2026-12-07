#pragma once
#include <stdint.h>

void input_init(void);
void input_poll(void);                  // lo llama ui_runloop_tick
void input_stick(float *x, float *y);   // stick izquierdo en [-1, 1] (acelerómetro)
void ui_touch_event(int finger, int phase, float x, float y); // uikit.c (0 began, 1 moved, 3 ended)

int input_bind_count(void);
const char *input_bind_label(int i);
const char *input_bind_button(int i);
uint32_t input_bind_mask(int i);
void input_bind_cycle(int i, int d);
void input_save_controls(void);
