/* SPDX-License-Identifier: GPL-3.0-only */
/* <math.h> for Mutable Instruments' code: single precision, our fastmath.h (no libm on the FM-1; the host uses the same
 * so the samples match). After Mutable Dreams' compat folder. */
#pragma once
#include "fastmath.h"
#define M_PI 3.14159265358979323846f
#define fabsf fm_fabsf
#define floorf fm_floorf
#define sqrtf fm_sqrtf
#define sinf fm_sinf
#define cosf fm_cosf
#define tanf fm_tanf
#define expf fm_expf
#define exp2f fm_exp2f
#define logf fm_logf
#define log2f fm_log2f
#define powf fm_powf
#define tanhf fm_tanhf
static inline float ceilf(float x) { return -fm_floorf(-x); }
static inline float fminf(float a, float b) { return a < b ? a : b; }
static inline float fmaxf(float a, float b) { return a > b ? a : b; }
