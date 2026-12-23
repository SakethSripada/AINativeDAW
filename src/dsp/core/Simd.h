#pragma once

#if defined (__SSE2__) || defined (_M_X64)
 #define DAW_DSP_SSE 1
 #include <emmintrin.h>
#elif defined (__aarch64__) || defined (_M_ARM64)
 #define DAW_DSP_NEON 1
 #include <arm_neon.h>
#endif

namespace daw::dsp
{
/** Four floats processed together. Use it where a recursion stops the compiler from
    vectorising; plain loops over arrays don't need it. */
struct Float4
{
   #if DAW_DSP_SSE
    using Native = __m128;

    static Float4 broadcast (float x)                           { return { _mm_set1_ps (x) }; }
    static Float4 load (const float* x)                         { return { _mm_loadu_ps (x) }; }
    void store (float* x) const                                 { _mm_storeu_ps (x, value); }

    /** These touch two floats and the first two lanes. */
    static Float4 loadPair (const float* x)                     { return { _mm_loadl_pi (_mm_setzero_ps(), reinterpret_cast<const __m64*> (x)) }; }
    void storePair (float* x) const                             { _mm_storel_pi (reinterpret_cast<__m64*> (x), value); }

    friend Float4 operator+ (Float4 a, Float4 b)                { return { _mm_add_ps (a.value, b.value) }; }
    friend Float4 operator- (Float4 a, Float4 b)                { return { _mm_sub_ps (a.value, b.value) }; }
    friend Float4 operator* (Float4 a, Float4 b)                { return { _mm_mul_ps (a.value, b.value) }; }
    friend Float4 max (Float4 a, Float4 b)                      { return { _mm_max_ps (a.value, b.value) }; }
    friend Float4 abs (Float4 a)                                { return { _mm_andnot_ps (_mm_set1_ps (-0.0f), a.value) }; }

    /** The first two lanes of a, then the first two of b. */
    friend Float4 lowHalves (Float4 a, Float4 b)                { return { _mm_movelh_ps (a.value, b.value) }; }
    friend Float4 highHalves (Float4 a, Float4 b)               { return { _mm_movehl_ps (b.value, a.value) }; }

    /** Turns { a0 a1 a2 a3 } and { b0 b1 b2 b3 } into { a0 b0 a1 b1 } and { a2 b2 a3 b3 }. */
    friend Float4 interleaveLow (Float4 a, Float4 b)            { return { _mm_unpacklo_ps (a.value, b.value) }; }
    friend Float4 interleaveHigh (Float4 a, Float4 b)           { return { _mm_unpackhi_ps (a.value, b.value) }; }
   #elif DAW_DSP_NEON
    using Native = float32x4_t;

    static Float4 broadcast (float x)                           { return { vdupq_n_f32 (x) }; }
    static Float4 load (const float* x)                         { return { vld1q_f32 (x) }; }
    void store (float* x) const                                 { vst1q_f32 (x, value); }
    static Float4 loadPair (const float* x)                     { return { vcombine_f32 (vld1_f32 (x), vdup_n_f32 (0)) }; }
    void storePair (float* x) const                             { vst1_f32 (x, vget_low_f32 (value)); }
    friend Float4 operator+ (Float4 a, Float4 b)                { return { vaddq_f32 (a.value, b.value) }; }
    friend Float4 operator- (Float4 a, Float4 b)                { return { vsubq_f32 (a.value, b.value) }; }
    friend Float4 operator* (Float4 a, Float4 b)                { return { vmulq_f32 (a.value, b.value) }; }
    friend Float4 max (Float4 a, Float4 b)                      { return { vmaxq_f32 (a.value, b.value) }; }
    friend Float4 abs (Float4 a)                                { return { vabsq_f32 (a.value) }; }
    friend Float4 lowHalves (Float4 a, Float4 b)                { return { vcombine_f32 (vget_low_f32 (a.value), vget_low_f32 (b.value)) }; }
    friend Float4 highHalves (Float4 a, Float4 b)               { return { vcombine_f32 (vget_high_f32 (a.value), vget_high_f32 (b.value)) }; }
    friend Float4 interleaveLow (Float4 a, Float4 b)            { return { vzip1q_f32 (a.value, b.value) }; }
    friend Float4 interleaveHigh (Float4 a, Float4 b)           { return { vzip2q_f32 (a.value, b.value) }; }
   #else
    #error "Add this processor's four-lane float instructions here"
   #endif

    Native value;
};

inline float maxLane (Float4 a)
{
    float lanes[4];
    a.store (lanes);
    const float low = lanes[0] > lanes[1] ? lanes[0] : lanes[1];
    const float high = lanes[2] > lanes[3] ? lanes[2] : lanes[3];
    return low > high ? low : high;
}
}
