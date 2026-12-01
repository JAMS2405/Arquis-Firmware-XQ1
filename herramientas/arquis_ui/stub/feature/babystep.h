// STUB: feature/babystep.h real -> Babystep babystep; axis_total[] (BABYSTEP_DISPLAY_TOTAL); add_steps(axis, pasos)
#pragma once
#include <stdint.h>
#include "../module/motion.h"
#define BS_TOTAL_IND(A) 0
class Babystep { public: static int16_t axis_total[1]; static void add_steps(const int axis, const int16_t distance); static void add_mm(const int axis, const float mm); };
extern Babystep babystep;
