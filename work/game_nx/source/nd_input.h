/* nd_input.h -- Switch multi-touch & Joy-Con analog stick input for 9Dragons NX. */
#ifndef ND_INPUT_H
#define ND_INPUT_H

#include <stdint.h>

/* Exact 68-byte (0x44) UnityEngine.Touch value-type layout in IL2CPP ARM64 */
typedef struct {
  int32_t fingerId;
  float   pos_x, pos_y;
  float   raw_x, raw_y;
  float   delta_x, delta_y;
  float   deltaTime;
  int32_t tapCount;
  int32_t phase;          /* 0=Began, 1=Moved, 2=Stationary, 3=Ended, 4=Canceled */
  int32_t type;           /* 0=Direct */
  float   pressure;
  float   maxPressure;
  float   radius;
  float   radiusVariance;
  float   altitudeAngle;
  float   azimuthAngle;
} NdUnityTouch;

void nd_input_init(void);
void nd_input_tick(void);

int  nd_input_touch_count(void);
int  nd_input_get_touch(int index, NdUnityTouch *out);
void nd_input_left_stick(float *x, float *y);
void nd_input_right_stick(float *x, float *y);

uint64_t nd_input_buttons_down(void);
uint64_t nd_input_buttons_held(void);
uint64_t nd_input_consume_buttons_down(uint64_t mask);

/* Unity bottom-left screen coordinates [0..screen_width, 0..screen_height] */
void nd_input_mouse_pos(float *x, float *y);
int  nd_input_mouse_down(void);
int  nd_input_mouse_down_edge(void);
int  nd_input_mouse_up_edge(void);
void nd_input_reset_after_applet(void);

#endif /* ND_INPUT_H */
