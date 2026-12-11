//
// arm_math.h
//
// Golem: the few CMSIS-DSP functions Synth_Dexed uses, in plain C++, so the
// DX7 engine builds without CMSIS (in the firmware and in the host tests).
// Only for Synth_Dexed: include/dx7 is on its include path alone.
//
// This file is part of mt32-pi (GPL-3.0-or-later).
//

#ifndef _golem_dx7_arm_math_h
#define _golem_dx7_arm_math_h

#include <math.h>
#include <stdint.h>

// Arduino's and Circle's name for bool, which Synth_Dexed's compressor uses
#if !defined(boolean)
typedef bool boolean;
#endif

typedef float float32_t;
typedef int16_t q15_t;

typedef enum
{
	ARM_MATH_SUCCESS = 0,
	ARM_MATH_ARGUMENT_ERROR = -1,
} arm_status;

static inline void arm_fill_f32(float32_t value, float32_t* pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; ++i)
		pDst[i] = value;
}

// Rounded and saturated, as CMSIS does
static inline void arm_float_to_q15(const float32_t* pSrc, q15_t* pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; ++i)
	{
		float32_t v = pSrc[i] * 32768.0f;
		v += v > 0.0f ? 0.5f : -0.5f;
		pDst[i] = v >= 32767.0f ? 32767 : v <= -32768.0f ? -32768 : static_cast<q15_t>(v);
	}
}

static inline void arm_scale_f32(const float32_t* pSrc, float32_t scale, float32_t* pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; ++i)
		pDst[i] = pSrc[i] * scale;
}

static inline void arm_mult_f32(const float32_t* pSrcA, const float32_t* pSrcB, float32_t* pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; ++i)
		pDst[i] = pSrcA[i] * pSrcB[i];
}

static inline void arm_offset_f32(const float32_t* pSrc, float32_t offset, float32_t* pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; ++i)
		pDst[i] = pSrc[i] + offset;
}

static inline void arm_sub_f32(const float32_t* pSrcA, const float32_t* pSrcB, float32_t* pDst, uint32_t blockSize)
{
	for (uint32_t i = 0; i < blockSize; ++i)
		pDst[i] = pSrcA[i] - pSrcB[i];
}

static inline float32_t arm_sin_f32(float32_t x) { return sinf(x); }
static inline float32_t arm_cos_f32(float32_t x) { return cosf(x); }

static inline arm_status arm_sqrt_f32(float32_t in, float32_t* pOut)
{
	if (in < 0.0f)
	{
		*pOut = 0.0f;
		return ARM_MATH_ARGUMENT_ERROR;
	}
	*pOut = sqrtf(in);
	return ARM_MATH_SUCCESS;
}

// Direct form I biquads, CMSIS layout: per stage the coefficients b0 b1 b2
// a1 a2 (a1 and a2 with the opposite sign of the usual notation) and the
// state x[n-1] x[n-2] y[n-1] y[n-2]
typedef struct
{
	uint32_t numStages;
	float32_t* pState;
	const float32_t* pCoeffs;
} arm_biquad_casd_df1_inst_f32;

static inline void arm_biquad_cascade_df1_init_f32(arm_biquad_casd_df1_inst_f32* S, uint8_t numStages,
                                                   const float32_t* pCoeffs, float32_t* pState)
{
	S->numStages = numStages;
	S->pCoeffs = pCoeffs;
	S->pState = pState;
	for (uint32_t i = 0; i < 4u * numStages; ++i)
		pState[i] = 0.0f;
}

static inline void arm_biquad_cascade_df1_f32(const arm_biquad_casd_df1_inst_f32* S, const float32_t* pSrc,
                                              float32_t* pDst, uint32_t blockSize)
{
	const float32_t* pIn = pSrc;
	for (uint32_t s = 0; s < S->numStages; ++s)
	{
		const float32_t* c = S->pCoeffs + 5 * s;
		float32_t* st = S->pState + 4 * s;
		float32_t x1 = st[0], x2 = st[1], y1 = st[2], y2 = st[3];
		for (uint32_t i = 0; i < blockSize; ++i)
		{
			const float32_t x0 = pIn[i];
			const float32_t y0 = c[0] * x0 + c[1] * x1 + c[2] * x2 + c[3] * y1 + c[4] * y2;
			x2 = x1; x1 = x0;
			y2 = y1; y1 = y0;
			pDst[i] = y0;
		}
		st[0] = x1; st[1] = x2; st[2] = y1; st[3] = y2;
		pIn = pDst;
	}
}

#endif
