// The decompilation and its sidecars are provided for interoperability and preservation only.
// No license is granted beyond that. The MIT grant does not apply to decomp/.
// kid_overrides_float_v1_04.cpp v1.04 — KiD resnap3 production promotion.
#include "kid_pch.h"
#include <atomic>
#include <cmath>
#include <cstdint>

namespace {
// swapin_rt.h v1.00 - helpers used by translated overrides (PPC/MSVC guest integer semantics, no host UB).
// The title precompiled header provides REX_LOAD_* and REX_STORE_*.

// divw/divwu/divd/divdu as ReXGlue lowers them: x/0 and INT_MIN/-1 yield 0.
static inline int32_t sw_divs32(int32_t a, int32_t b) { return (b && !(a == INT32_MIN && b == -1)) ? a / b : 0; }
static inline uint32_t sw_divu32(uint32_t a, uint32_t b) { return b ? a / b : 0; }
static inline int64_t sw_divs64(int64_t a, int64_t b) { return (b && !(a == INT64_MIN && b == -1)) ? a / b : 0; }
static inline uint64_t sw_divu64(uint64_t a, uint64_t b) { return b ? a / b : 0; }
// MSVC remainder = a - (a / b) * b (divw; mullw; subf).
static inline int32_t sw_mods32(int32_t a, int32_t b) { return (int32_t)((uint32_t)a - (uint32_t)sw_divs32(a, b) * (uint32_t)b); }
static inline uint32_t sw_modu32(uint32_t a, uint32_t b) { return a - sw_divu32(a, b) * b; }
static inline int64_t sw_mods64(int64_t a, int64_t b) { return (int64_t)((uint64_t)a - (uint64_t)sw_divs64(a, b) * (uint64_t)b); }
static inline uint64_t sw_modu64(uint64_t a, uint64_t b) { return a - sw_divu64(a, b) * b; }
// slw/srw/sraw use a 6-bit count, sld/srd/srad a 7-bit count.
static inline int32_t sw_shls32(int32_t a, uint32_t n) { return (n & 0x20) ? 0 : (int32_t)((uint32_t)a << (n & 31)); }
static inline uint32_t sw_shlu32(uint32_t a, uint32_t n) { return (n & 0x20) ? 0 : a << (n & 31); }
static inline int32_t sw_shrs32(int32_t a, uint32_t n) { return (n & 0x20) ? (a < 0 ? -1 : 0) : a >> (n & 31); }
static inline uint32_t sw_shru32(uint32_t a, uint32_t n) { return (n & 0x20) ? 0 : a >> (n & 31); }
static inline int64_t sw_shls64(int64_t a, uint32_t n) { return (n & 0x40) ? 0 : (int64_t)((uint64_t)a << (n & 63)); }
static inline uint64_t sw_shlu64(uint64_t a, uint32_t n) { return (n & 0x40) ? 0 : a << (n & 63); }
static inline int64_t sw_shrs64(int64_t a, uint32_t n) { return (n & 0x40) ? (a < 0 ? -1 : 0) : a >> (n & 63); }
static inline uint64_t sw_shru64(uint64_t a, uint32_t n) { return (n & 0x40) ? 0 : a >> (n & 63); }
// Pointer difference = exact division: arithmetic shift by the power-of-two part, multiply by the odd part's inverse.
static inline int32_t sw_ptrdiff(uint32_t a, uint32_t b, uint32_t size) {
  int32_t d = (int32_t)(a - b);
  int k = __builtin_ctz(size);
  uint32_t odd = size >> k, inv = odd;
  for (int i = 0; i < 5; i++) inv *= 2u - odd * inv;  // Newton: inverse mod 2^32
  return (int32_t)((uint32_t)(d >> k) * inv);
}
// swapin_rt_laneA.h v1.00 - lane A (v4.08) helpers for translated overrides: MSVC/PPC intrinsics and inlined CRT
// routines on big-endian guest memory. Needs REX_LOAD_*/REX_STORE_*/REX_RAW_ADDR and the REX_*_GLOBAL_LOCK macros
// (ncaab10_pch.h in the game, rt_harness7_laneA.h in the harness). Every name is swA_-prefixed (no clash with lanes B/C).

// rlwnm/rldcl: the count is taken mod 32 / mod 64, as MSVC's _rotl/_rotr define it.
static inline uint32_t swA_rotl32(uint32_t x, int32_t n) { return __builtin_rotateleft32(x, (uint32_t)n & 31u); }
static inline uint32_t swA_rotr32(uint32_t x, int32_t n) { return __builtin_rotateright32(x, (uint32_t)n & 31u); }
static inline uint64_t swA_rotl64(uint64_t x, int32_t n) { return __builtin_rotateleft64(x, (uint32_t)n & 63u); }
static inline uint64_t swA_rotr64(uint64_t x, int32_t n) { return __builtin_rotateright64(x, (uint32_t)n & 63u); }
// cntlzw/cntlzd: defined for 0 (32/64), unlike __builtin_clz.
static inline uint32_t swA_clz32(uint32_t x) { return x ? (uint32_t)__builtin_clz(x) : 32u; }
static inline uint32_t swA_clz64(uint64_t x) { return x ? (uint32_t)__builtin_clzll(x) : 64u; }

// 32-bit MSVC _Interlocked* exactly as the recompiled lwarx/stwcx. loop does it: mfmsr (global-lock check),
// mtmsrd r13 + global lock, load-reserve, compare_exchange (acq_rel/acquire), mtmsrd back + unlock, retry on failure.
// op: 0 increment (returns new), 1 decrement (new), 2 exchange (old), 3 exchange-add (old), 4 compare-exchange (old;
// a failed compare stores the unchanged value back, which is invisible in memory).
static inline uint32_t swA_interlocked(PPCContext& ctx, uint8_t* base, uint32_t ea, int op, uint32_t v, uint32_t cmp) {
  for (;;) {
    uint64_t m = REX_CHECK_GLOBAL_LOCK();
    ctx.msr = (ctx.r13.u32 & 0x8020) | (ctx.msr & ~0x8020);
    REX_ENTER_GLOBAL_LOCK();
    uint32_t res = *(uint32_t*)REX_RAW_ADDR(ea);
    uint32_t old = __builtin_bswap32(res), nv;
    switch (op) {
      case 0: nv = old + 1u; break;
      case 1: nv = old - 1u; break;
      case 2: nv = v; break;
      case 3: nv = old + v; break;
      default: nv = old == cmp ? v : old; break;
    }
    bool ok = reinterpret_cast<std::atomic<uint32_t>*>(REX_RAW_ADDR(ea))->compare_exchange_strong(
        res, __builtin_bswap32(nv), std::memory_order_acq_rel, std::memory_order_acquire);
    ctx.msr = (m & 0x8020) | (ctx.msr & ~0x8020);
    REX_LEAVE_GLOBAL_LOCK();
    if (ok) return op <= 1 ? nv : old;
  }
}

// CRT routines MSVC expanded inline (the original body has no call for them).
static inline uint32_t swA_strlen(uint8_t* base, uint32_t p) {
  uint32_t n = 0;
  while (REX_LOAD_U8(p + n)) n++;
  return n;
}
static inline int32_t swA_strcmp(uint8_t* base, uint32_t a, uint32_t b) {
  for (;; a++, b++) {
    uint8_t x = REX_LOAD_U8(a), y = REX_LOAD_U8(b);
    if (x != y) return x < y ? -1 : 1;
    if (!x) return 0;
  }
}
static inline uint32_t swA_strcpy(uint8_t* base, uint32_t d, uint32_t s) {
  uint32_t o = d;
  uint8_t ch;
  do {
    ch = REX_LOAD_U8(s++);
    REX_STORE_U8(d++, ch);
  } while (ch);
  return o;
}
static inline uint32_t swA_memset(uint8_t* base, uint32_t d, int32_t v, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) REX_STORE_U8(d + i, (uint8_t)v);
  return d;
}
static inline uint32_t swA_memcpy(uint8_t* base, uint32_t d, uint32_t s, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) REX_STORE_U8(d + i, REX_LOAD_U8(s + i));
  return d;
}
static inline int32_t swA_memcmp(uint8_t* base, uint32_t a, uint32_t b, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) {
    uint8_t x = REX_LOAD_U8(a + i), y = REX_LOAD_U8(b + i);
    if (x != y) return x < y ? -1 : 1;
  }
  return 0;
}
// swapin_rt_laneB_v1_00.h v1.00 - KiD port of NCAA swapin_rt_laneB_v1_02.h
// swapin_rt_laneB_v1_02.h v1.02 - v1.01 + MSVC/PPC fp intrinsics as the recomp lowers the instructions: fabs (sign
//   bit cleared), sqrt/sqrtf (fsqrt/fsqrts), __fsel (hookable like the comparisons), __fctiwz/__fctidz (the FPR bit
//   pattern the recomp leaves: fctiwz NaN -> 0x0000000080000000, else the sign-extended int32), __fcfid (FPR bits as
//   int64 -> double).
// swapin_rt_laneB_v1_01.h v1.01 - v1.00 + fp comparison helpers (fcmpu semantics: an unordered operand makes
//   <, <=, >, >=, == false and != true). Built with SWAPIN_FCMP_HOOK (harness only), each call may be forced
//   "unordered" to prove the NaN branch sense against the original; in the game they are the plain operators.
// swapin_rt_laneB.h v1.00 - lane B (v4.08) floating-point helpers for translated overrides. FP values live in host
// doubles exactly like the recomp's FPRs (ctx.fN.f64); these mirror the recomp's lowering instruction for instruction.
// Overrides using them start with "#pragma clang fp contract(off)" so the host compiler never fuses a*b+c on its own.

// frsp, and the result rounding of every single-precision op (fadds/fsubs/fmuls/fdivs/fmadds...): double(float(x)).
static inline double sw_rs(double x) { return (double)(float)x; }
// lfs / stfs / lfd / stfd: bit moves through float or double, as the recomp does (temp.f32 / ctx.fN.u64).
static inline double sw_lfs(uint32_t b) { return (double)__builtin_bit_cast(float, b); }
static inline uint32_t sw_stfs(double x) { return __builtin_bit_cast(uint32_t, (float)x); }
static inline double sw_lfd(uint64_t b) { return __builtin_bit_cast(double, b); }
static inline uint64_t sw_stfd(double x) { return __builtin_bit_cast(uint64_t, x); }
// fctiwz as ReXGlue lowers it: NaN -> 0x80000000, >= INT_MAX -> INT_MAX, else cvttsd2si (out of range -> INT_MIN).
// The low 32 bits are what MSVC reads back (stfd + lwz / stfiwx).
static inline int32_t sw_fctiwz(double x) {
  if (x != x) return INT32_MIN;
  if (x >= 2147483647.0) return INT32_MAX;
  if (x <= -2147483649.0) return INT32_MIN;
  return (int32_t)x;
}
// fctidz as ReXGlue lowers it: NaN -> INT64_MIN, > 2^63 -> INT64_MAX, else cvttsd2si64 (out of range -> INT64_MIN).
static inline int64_t sw_fctidz(double x) {
  if (x != x) return INT64_MIN;
  if (x > 9223372036854775808.0) return INT64_MAX;
  if (x >= 9223372036854775808.0 || x < -9223372036854775808.0) return INT64_MIN;
  return (int64_t)x;
}

#ifdef SWAPIN_FCMP_HOOK
extern "C" bool swapin_fcmp_force();  // harness: true = treat this comparison as unordered (a NaN operand)
#define SW_FCMP_UNORDERED() swapin_fcmp_force()
#else
#define SW_FCMP_UNORDERED() false
#endif
static inline uint8_t sw_flt(double a, double b) { return !SW_FCMP_UNORDERED() && a < b; }
static inline uint8_t sw_fle(double a, double b) { return !SW_FCMP_UNORDERED() && a <= b; }
static inline uint8_t sw_fgt(double a, double b) { return !SW_FCMP_UNORDERED() && a > b; }
static inline uint8_t sw_fge(double a, double b) { return !SW_FCMP_UNORDERED() && a >= b; }
static inline uint8_t sw_feq(double a, double b) { return !SW_FCMP_UNORDERED() && a == b; }
static inline uint8_t sw_fne(double a, double b) { return SW_FCMP_UNORDERED() || a != b; }
static inline double sw_fabs(double x) { return __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, x) & ~0x8000000000000000ull); }
static inline double sw_fsqrt(double x) { return std::sqrt(x); }
static inline double sw_fsqrts(double x) { return sw_rs(std::sqrt(x)); }
static inline double sw_fsel(double c, double a, double b) { return (!SW_FCMP_UNORDERED() && c >= 0.0) ? a : b; }
static inline double sw_fctiwz_bits(double x) {
  int64_t v = x != x ? (int64_t)0x80000000u : (int64_t)sw_fctiwz(x);
  return __builtin_bit_cast(double, v);
}
static inline double sw_fctidz_bits(double x) { return __builtin_bit_cast(double, sw_fctidz(x)); }
static inline double sw_fcfid_bits(double x) { return (double)__builtin_bit_cast(int64_t, x); }
// swapin_rt_laneB3_v1_00.h v1.00 - KiD ReXGlue 0.13 port of NCAA swapin_rt_laneB3.h
// swapin_rt_laneB3.h v1.00 - lane B3 (v4.10) VMX value helpers. A __vector4 value is a PPCVRegister in the recomp's
// layout (16 bytes reversed: big-endian element i = host u32[3-i]); each helper is the recomp's simde sequence for
// the instruction (lvlx128/lvx128/stvx128/vspltw128 as emitted in the generated code), so results are bit-identical.
// Needs the recomp prelude (simde, rex::ppc::rex::ppc::simd::kVectorMaskL, REX_RAW_ADDR) and a guest base pointer named `base`.
static inline PPCVRegister sw_lvlx(uint8_t* base, uint32_t ea) {  // lvlx: bytes ea.. to the 16-byte boundary, left
  PPCVRegister v;
  simde_mm_store_si128((simde__m128i*)v.u8, simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)REX_RAW_ADDR(ea & ~0xF)),
                                                                  simde_mm_load_si128((simde__m128i*)&rex::ppc::simd::kVectorMaskL[(ea & 0xF) * 16])));
  return v;
}
static inline PPCVRegister sw_lvx(uint8_t* base, uint32_t ea) {  // lvx: aligned 16 bytes (address aligned down)
  PPCVRegister v;
  simde_mm_store_si128((simde__m128i*)v.u8, simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)REX_RAW_ADDR(ea & ~0xFu)),
                                                                  simde_mm_load_si128((simde__m128i*)rex::ppc::simd::kVectorMaskL)));
  return v;
}
static inline void sw_stvx(uint8_t* base, uint32_t ea, PPCVRegister v) {  // stvx: aligned 16 bytes (aligned down)
  simde_mm_store_si128((simde__m128i*)REX_RAW_ADDR(ea & ~0xFu),
                       simde_mm_shuffle_epi8(simde_mm_load_si128((simde__m128i*)v.u8), simde_mm_load_si128((simde__m128i*)rex::ppc::simd::kVectorMaskL)));
}
static inline PPCVRegister sw_vspltw(PPCVRegister v, int i) {  // vspltw: element i -> host lane 3-i, broadcast
  PPCVRegister r;
  simde__m128i x = simde_mm_load_si128((simde__m128i*)v.u32);
  switch (i) {
    case 0: x = simde_mm_shuffle_epi32(x, 0xFF); break;
    case 1: x = simde_mm_shuffle_epi32(x, 0xAA); break;
    case 2: x = simde_mm_shuffle_epi32(x, 0x55); break;
    default: x = simde_mm_shuffle_epi32(x, 0x00); break;
  }
  simde_mm_store_si128((simde__m128i*)r.u32, x);
  return r;
}
// swapin_rt_laneB4_v1_00.h v1.00 - KiD ReXGlue 0.13 port of NCAA swapin_rt_laneB4.h
// swapin_rt_laneB4.h v1.00 - lane B4 (v4.11) VMX arithmetic helpers (+ sw_vcmp_cr6 for record-form compares). Values are PPCVRegister in the recomp's layout
// (big-endian element i = host lane 3-i). Each helper body is the simde expression the recomp emits for the
// instruction (vmulfp128, vmaddfp, vnmsubfp, vmsum3fp128, vcsxwfp128, vrlimi128, vpermwi128, ... as found in the
// generated code), with immediates turned into template arguments computed by the translator exactly as the recomp
// computes them. Float ops run with flush mode on, as the recomp sets it before them (enableFlushMode); the previous
// mode is restored afterwards so surrounding scalar code keeps the recomp's flush-off state. Needs swapin_rt_laneB3.h.
struct SwVecFlush {  // flush mode on for one vector float op, previous mode restored
  PPCContext& c;
  bool was_off;
  explicit SwVecFlush(PPCContext& ctx) : c(ctx), was_off((ctx.fpscr.csr & PPCFPSCRRegister::kFlushMask) == 0) {
    c.fpscr.EnableFlushMode();
  }
  ~SwVecFlush() {
    if (was_off) c.fpscr.DisableFlushMode();
  }
};
#define SW_VPS(x) simde_mm_load_ps((x).f32)
#define SW_VSI(x) simde_mm_load_si128((simde__m128i*)(x).u8)
static inline PPCVRegister sw_vps(simde__m128 v) { PPCVRegister r; simde_mm_store_ps(r.f32, v); return r; }
static inline PPCVRegister sw_vsi(simde__m128i v) { PPCVRegister r; simde_mm_store_si128((simde__m128i*)r.u8, v); return r; }
// ---- float arithmetic (flush mode on)
static inline PPCVRegister sw_vaddfp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_add_ps(SW_VPS(a), SW_VPS(b))); }
static inline PPCVRegister sw_vsubfp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_sub_ps(SW_VPS(a), SW_VPS(b))); }
static inline PPCVRegister sw_vmulfp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_mul_ps(SW_VPS(a), SW_VPS(b))); }
static inline PPCVRegister sw_vmaddfp(PPCContext& ctx, PPCVRegister a, PPCVRegister b, PPCVRegister c) {  // a*b + c, unfused
  SwVecFlush f(ctx); return sw_vps(simde_mm_add_ps(simde_mm_mul_ps(SW_VPS(a), SW_VPS(b)), SW_VPS(c)));
}
static inline PPCVRegister sw_vnmsubfp(PPCContext& ctx, PPCVRegister a, PPCVRegister b, PPCVRegister c) {  // -(a*b - c)
  SwVecFlush f(ctx);
  return sw_vps(simde_mm_xor_ps(simde_mm_sub_ps(simde_mm_mul_ps(SW_VPS(a), SW_VPS(b)), SW_VPS(c)),
                                simde_mm_castsi128_ps(simde_mm_set1_epi32(int(0x80000000)))));
}
static inline PPCVRegister sw_vmsum3fp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_dp_ps(SW_VPS(a), SW_VPS(b), 0xEF)); }
static inline PPCVRegister sw_vmsum4fp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_dp_ps(SW_VPS(a), SW_VPS(b), 0xFF)); }
static inline PPCVRegister sw_vrsqrtefp(PPCContext& ctx, PPCVRegister a) { SwVecFlush f(ctx); return sw_vps(simde_mm_div_ps(simde_mm_set1_ps(1), simde_mm_sqrt_ps(SW_VPS(a)))); }
static inline PPCVRegister sw_vrefp(PPCContext& ctx, PPCVRegister a) { SwVecFlush f(ctx); return sw_vps(simde_mm_div_ps(simde_mm_set1_ps(1), SW_VPS(a))); }
static inline PPCVRegister sw_vmaxfp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_max_ps(SW_VPS(a), SW_VPS(b))); }
static inline PPCVRegister sw_vminfp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_min_ps(SW_VPS(a), SW_VPS(b))); }
static inline PPCVRegister sw_vrfim(PPCContext& ctx, PPCVRegister a) { SwVecFlush f(ctx); return sw_vps(simde_mm_round_ps(SW_VPS(a), SIMDE_MM_FROUND_TO_NEG_INF | SIMDE_MM_FROUND_NO_EXC)); }
static inline PPCVRegister sw_vcmpgtfp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_cmpgt_ps(SW_VPS(a), SW_VPS(b))); }
static inline PPCVRegister sw_vcmpgefp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_cmpge_ps(SW_VPS(a), SW_VPS(b))); }
static inline PPCVRegister sw_vcmpeqfp(PPCContext& ctx, PPCVRegister a, PPCVRegister b) { SwVecFlush f(ctx); return sw_vps(simde_mm_cmpeq_ps(SW_VPS(a), SW_VPS(b))); }
template <unsigned SCALEBITS>  // vcfsx / vcsxwfp128 with a non-zero scale: multiply by the constant the recomp uses
static inline PPCVRegister sw_vcfsx_scaled(PPCContext& ctx, PPCVRegister a) {
  SwVecFlush f(ctx);
  return sw_vps(simde_mm_mul_ps(simde_mm_cvtepi32_ps(SW_VSI(a)), simde_mm_castsi128_ps(simde_mm_set1_epi32(int(SCALEBITS)))));
}
static inline PPCVRegister sw_vcfsx0(PPCContext& ctx, PPCVRegister a) { SwVecFlush f(ctx); return sw_vps(simde_mm_cvtepi32_ps(SW_VSI(a))); }
// ---- integer / logical / permute (no flush dependency)
static inline PPCVRegister sw_vand(PPCVRegister a, PPCVRegister b) { return sw_vsi(simde_mm_and_si128(SW_VSI(a), SW_VSI(b))); }
static inline PPCVRegister sw_vandc(PPCVRegister a, PPCVRegister b) { return sw_vsi(simde_mm_andnot_si128(SW_VSI(b), SW_VSI(a))); }
static inline PPCVRegister sw_vor(PPCVRegister a, PPCVRegister b) { return sw_vsi(simde_mm_or_si128(SW_VSI(a), SW_VSI(b))); }
static inline PPCVRegister sw_vxor(PPCVRegister a, PPCVRegister b) { return sw_vsi(simde_mm_xor_si128(SW_VSI(a), SW_VSI(b))); }
static inline PPCVRegister sw_vsel(PPCVRegister a, PPCVRegister b, PPCVRegister c) {  // (a & ~c) | (b & c)
  return sw_vsi(simde_mm_or_si128(simde_mm_andnot_si128(SW_VSI(c), SW_VSI(a)), simde_mm_and_si128(SW_VSI(c), SW_VSI(b))));
}
static inline PPCVRegister sw_vslw(PPCVRegister a, PPCVRegister b) {
  simde__m128i shift = simde_mm_and_si128(SW_VSI(b), simde_mm_set1_epi32(0x1F));
  return sw_vsi(simde_mm_sllv_epi32(SW_VSI(a), shift));
}
static inline PPCVRegister sw_vperm(PPCVRegister a, PPCVRegister b, PPCVRegister c) {
  return sw_vsi(rex::ppc::simd::PermuteBytes(SW_VSI(a), SW_VSI(b), SW_VSI(c)));
}
template <int IMM>  // vspltisw: sign-extended 5-bit immediate in every word
static inline PPCVRegister sw_vspltisw() { return sw_vsi(simde_mm_set1_epi32(int(IMM))); }
template <int CTRL>  // vpermwi128: host shuffle control computed from the PPC immediate (element order reversed)
static inline PPCVRegister sw_vpermwi(PPCVRegister a) { return sw_vsi(simde_mm_shuffle_epi32(SW_VSI(a), CTRL)); }
template <int MASK, int PERM>  // vrlimi128: blend rotated b into a (MASK and PERM as the recomp emits them)
static inline PPCVRegister sw_vrlimi(PPCVRegister a, PPCVRegister b) {
  return sw_vps(simde_mm_blend_ps(SW_VPS(a), simde_mm_permute_ps(SW_VPS(b), PERM), MASK));
}
template <int SEL>  // vspltb: byte SEL (big-endian) broadcast; host index 15-SEL
static inline PPCVRegister sw_vspltb(PPCVRegister a) { return sw_vsi(simde_mm_shuffle_epi8(SW_VSI(a), simde_mm_set1_epi8(char(15 - SEL)))); }
// element access: big-endian element i is host lane 3-i
static inline uint32_t sw_vget_u32(PPCVRegister v, int i) { return v.u32[3 - i]; }
#undef SW_VPS
#undef SW_VSI
// record-form compares (vcmp*fp128.): the recomp's ctx.cr6.setFromMask(result, 0xF) read back with mfocrf:
// lt (all lanes true) -> bit 7, eq (no lane true) -> bit 5, gt = so = 0.
static inline uint32_t sw_vcmp_cr6(PPCVRegister r) {
  int m = simde_mm_movemask_ps(simde_mm_load_ps(r.f32));
  return (uint32_t)((m == 0xF) << 7) | (uint32_t)((m == 0) << 5);
}
// brace initialisation {a, b, c, d} of a __vector4 (float members; missing ones are +0.0f): element i -> host lane 3-i
static inline PPCVRegister sw_vmake4f(double a, double b, double c, double d) {
  PPCVRegister r;
  r.u32[3] = sw_stfs(a); r.u32[2] = sw_stfs(b); r.u32[1] = sw_stfs(c); r.u32[0] = sw_stfs(d);
  return r;
}
}  // namespace

extern "C" void sub_822625E0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_822626A0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82263F40(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82267CA0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8229E5A8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8229E760(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_822A15D0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_822A2438(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_822EA8F8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82308340(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8230B538(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_823177E0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82372A10(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82373318(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82373C20(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_823744B0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82374CA8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_823754A0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82384528(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8239CD20(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8239CE48(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_823A0BC8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_823AAD80(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82401B60(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82412140(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82417948(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82427AC8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8244B650(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82468E88(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8247D250(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8247F070(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8247F638(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8247FD58(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8248BF80(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82493978(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8249FA60(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8249FB40(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8249FBD0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_824A0C90(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_824A2488(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_824B65E8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_824D39E8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82503AF0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82503BD8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82503E78(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82503F18(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82504390(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82504468(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82585938(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82595810(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825A6530(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825B9708(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825B9868(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825B9B98(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825BA3A8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825BAEE8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825DD338(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82633F70(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82634048(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82661E58(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_826A8980(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_826AAC38(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_826C6610(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_826D8218(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_826D9630(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_826E4C38(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_826E9910(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82757E70(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82774058(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_827AA510(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8286C1D8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_828CDD70(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_828CDFE8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82A650E8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82A7C708(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82AAF8C8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B35980(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B59810(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B5A5D8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B5C038(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B5EFF8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B66578(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82BACCD0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82BD9F78(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82BE1C20(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82BE1C50(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82BED2D8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82BFD2B0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82BFDAC0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82C0B348(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82C0B3D0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82C2AD10(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82C47748(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82CBCD00(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82CBCE70(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82CD0B88(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82CD0CC0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82CD0DF8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82CD0FF0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82CD1130(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82D0D718(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82D0D7C0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82D0DBF0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82D13D20(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82D13E28(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82D13F08(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82D43FD8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DBBD18(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DBBE88(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD5FF0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD5FF8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD6348(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD6618(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD66E0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD67A8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD6888(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD6968(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD6A48(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD6AA8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD7750(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DD7F70(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DDB280(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82DDB320(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82E1CF58(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82E26870(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82E2B240(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82E2F010(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82E8C8B8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82E8CE88(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82EA06F0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82EAC860(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82EB0BF8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82EB10F0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82EB8478(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82EFEDA8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F25F28(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F35A40(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F45118(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F474C0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F665F8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F683A0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F69B80(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F6AE90(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F6CBD8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F6F048(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F70CA0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82FAA8F0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82FB4908(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82FC3B00(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82FE3A78(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82FEA9C8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82FED910(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_83011240(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_824B4F38(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_824B6AE8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B5ACF8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B5B958(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B5BBA0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B5BDE8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82BDB688(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82BEDAA0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82C1ADE0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82C1CBE8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82E1E1D0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82E28C70(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82F44F98(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82FD2020(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_822A1228(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82376C48(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82379260(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82433708(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825858B0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8259E738(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825AFBB0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_825DFB38(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8261C2C8(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_8263C090(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_826614A0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_826E9968(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82B63DB0(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82FD0A40(PPCContext& __restrict ctx, uint8_t* base);
extern "C" void sub_82FF91F8(PPCContext& __restrict ctx, uint8_t* base);

// Guest address 0x82261B70
extern "C" void sub_82261B70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  uint32_t a4_arg4 = (uint32_t)ctx.r7.u64;
  {
    double v5_value;
    (void)((v5_value = (sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 44u)))))));
    REX_STORE_U32(a3_arg3, sw_stfs(v5_value));
    REX_STORE_U32(a4_arg4, sw_stfs(v5_value));
  }
}
// Guest address 0x82262898
extern "C" void sub_82262898(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    uint32_t v0_ptr = ((uint32_t)(0x820A07E0U));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v0_ptr) + 40u)))); return; }
  }
}
// Guest address 0x82267798
extern "C" void sub_82267798(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 132u)))); return; }
  }
}
// Guest address 0x8227F318
extern "C" void sub_8227F318(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 44u))))));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x82281EA0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82281EA0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82281EA0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0x384ULL))))))));
    if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c1 = v2_p; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x82281EC4u; sub_826E9910(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      (void)((v2_p = (uint32_t)(({ ctx.lr = 0x82281EC8u; sub_822A1228(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }))));
      if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        (void)(({ uint32_t _c2 = v2_p; double _c3 = a1_f; double _c4 = sw_lfs(REX_LOAD_U32(((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.lr = 0x82281EE4u; sub_826C6610(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82281F70
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82281F70(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82281F70(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x1CCULL)))))));
    if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c1 = v2_p; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x82281F94u; sub_826E9910(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      (void)((v2_p = (uint32_t)(({ ctx.lr = 0x82281F98u; sub_822A1228(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }))));
      if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        (void)(({ uint32_t _c2 = v2_p; double _c3 = a1_f; double _c4 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.lr = 0x82281FB4u; sub_826C6610(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82284458
extern "C" void sub_82284458(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)sw_fctiwz((sw_rs((sw_lfs(REX_LOAD_U32(a0_arg0)) - sw_lfs(REX_LOAD_U32(a1_arg1)))))))); return; }
  }
}
// Guest address 0x82291088
extern "C" void sub_82291088(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_ptr1;
    uint32_t v3_ptr2;
    uint32_t v4_ptr3;
    REX_STORE_U32(((uint32_t)((v1_self) + 232u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 224u))))));
    (void)((v2_ptr1 = (uint32_t)(((uint32_t)REX_LOAD_U32(0x83989594U)))));
    (void)((v3_ptr2 = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr1) + 80u)))))));
    (void)((v4_ptr3 = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr2) + 60u)))))))));
    REX_STORE_U32(((uint32_t)((v1_self) + 236u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr3) + 1188u))))));
  }
}
// Guest address 0x822A0BA0
extern "C" void sub_822A0BA0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_a = ctx.f1.f64;
  double a1_b = ctx.f2.f64;
  double a2_c = ctx.f3.f64;
  {
    if (sw_flt(a0_a, a1_b))
      { ctx.f1.f64 = a1_b; return; }
    if (sw_flt(a0_a, a2_c))
      { ctx.f1.f64 = a0_a; return; }
    { ctx.f1.f64 = a2_c; return; }
  }
}
// Guest address 0x822A2848
extern "C" void sub_822A2848(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    if (((uint8_t)(((((uint8_t)(((sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))))) && ((sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))))))))) && ((sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
  }
}
// Guest address 0x822B96D0
extern "C" void sub_822B96D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_self;
    uint32_t v2_value = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_ptr) + 176u))));
    if (((uint8_t)(((uint32_t)(v2_value)) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      { return; }
    }
    REX_STORE_U32(((uint32_t)((v1_ptr) + 156u)), sw_stfs(sw_lfs(REX_LOAD_U32(v2_value))));
  }
}
// Guest address 0x822BFBB8
extern "C" void sub_822BFBB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint64_t a1_b = (uint64_t)ctx.r4.u64;
  double a2_c = ctx.f1.f64;
  {
    if (((uint8_t)(((uint64_t)(a1_b)) == ((uint64_t)(((uint64_t)REX_LOAD_U64((((uint32_t)REX_LOAD_U32(0x8398B20CU))))))))))
    {
      REX_STORE_U32(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0x8ULL)))))), sw_stfs(a2_c));
      { return; }
    }
    if (((uint8_t)(((uint64_t)(a1_b)) == ((uint64_t)(((uint64_t)REX_LOAD_U64(((((uint32_t)((((uint32_t)REX_LOAD_U32(0x8398B20CU))) + (uint32_t)(((int32_t)0x8ULL)))))))))))))
    {
      REX_STORE_U32(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0xCULL)))))), sw_stfs(a2_c));
    }
  }
}
// Guest address 0x822BFF68
extern "C" void sub_822BFF68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint64_t a1_key = (uint64_t)ctx.r4.u64;
  double a2_f = ctx.f1.f64;
  {
    if (((uint8_t)(((uint64_t)(a1_key)) == ((uint64_t)(((uint64_t)REX_LOAD_U64(((uint32_t)REX_LOAD_U32(0x8398B2F0U)))))))))
    {
      REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL))))), sw_stfs(a2_f));
      { return; }
    }
    if (((uint8_t)(((uint64_t)(a1_key)) == ((uint64_t)(((uint64_t)REX_LOAD_U64((((uint32_t)((((uint32_t)REX_LOAD_U32(0x8398B2F0U))) + (uint32_t)(((int32_t)0x8ULL))))))))))))
    {
      REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xCULL))))), sw_stfs(a2_f));
    }
  }
}
// Guest address 0x822C00E0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_822C00E0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_822C00E0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint64_t a1_arg1 = (uint64_t)ctx.r4.u64;
  double a2_farg0 = ctx.f1.f64;
  {
    uint32_t v3_self = a0_arg0;
    if (((uint8_t)(((uint64_t)(a1_arg1)) == ((uint64_t)(((uint64_t)REX_LOAD_U64(((uint32_t)((((uint32_t)REX_LOAD_U32(0x8398B270U))) + 0u)))))))))
    {
      REX_STORE_U32(((uint32_t)((v3_self) + 8u)), sw_stfs(a2_farg0));
      { return; }
    }
    if (((uint8_t)(((uint64_t)(a1_arg1)) == ((uint64_t)(((uint64_t)REX_LOAD_U64(((uint32_t)((((uint32_t)REX_LOAD_U32(0x8398B270U))) + 8u)))))))))
    {
      REX_STORE_U32(((uint32_t)((v3_self) + 12u)), sw_stfs(a2_farg0));
      { return; }
    }
    if (((uint8_t)(((uint64_t)(a1_arg1)) == ((uint64_t)(((uint64_t)REX_LOAD_U64(((uint32_t)((((uint32_t)REX_LOAD_U32(0x8398B270U))) + 16u)))))))))
    {
      REX_STORE_U32(((uint32_t)((v3_self) + 16u)), sw_stfs(a2_farg0));
      { return; }
    }
    if (((uint8_t)(((uint64_t)(a1_arg1)) == ((uint64_t)(((uint64_t)REX_LOAD_U64(((uint32_t)((((uint32_t)REX_LOAD_U32(0x8398B270U))) + 24u)))))))))
    {
      REX_STORE_U32(((uint32_t)((v3_self) + 20u)), sw_stfs(a2_farg0));
    }
  }
}
// Guest address 0x822C15B0
extern "C" void sub_822C15B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_c = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    if (((uint8_t)(((uint32_t)(a2_c)) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    if (((uint8_t)(((uint32_t)(a1_b)) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    uint32_t v3_obj = ((uint32_t)REX_LOAD_U32((((uint32_t)((a2_c) + (uint32_t)(((int32_t)0x60ULL)))))));
    double v4_f = sw_lfs(REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x4CULL)))))));
    uint64_t v5_v = ((uint64_t)REX_LOAD_U64((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x40ULL)))))));
    (void)(({ uint32_t _c1 = v3_obj; uint64_t _c2 = v5_v; double _c3 = v4_f; int32_t _c4 = ((int32_t)0x0ULL); uint32_t _f5 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v3_obj))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.r6.s64 = (int64_t)_c4; ctx.ctr.u64 = _f5; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f5); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x822CC2F8
extern "C" void sub_822CC2F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(((uint32_t)((0x820A07E0U) + 480u)))); return; }
  }
}
// Guest address 0x82318BE0
extern "C" void sub_82318BE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_dst = (uint32_t)ctx.r3.u64;
  uint32_t a1_a = (uint32_t)ctx.r4.u64;
  const uint64_t a1_a__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 160u;  // original frame: stwu r1,-160(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 160u;  // r1 inside the body; frame objects live at fp+off
  {
    (void)(({ uint32_t _c1 = ((uint32_t)(fp + 80)); uint32_t _c2 = a1_a; uint32_t _c3 = 0x8398A644U; ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = a1_a__raw; ctx.r5.u64 = (uint64_t)_c3; ctx.lr = 0x82318C04u; sub_8230B538(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    { uint32_t _rv = a0_dst; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.u64 = (uint64_t)(uint32_t)(uint32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823452B0
extern "C" void sub_823452B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(a2_arg2))));
  }
}
// Guest address 0x823452C0
extern "C" void sub_823452C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_c = (uint32_t)ctx.r5.u64;
  const uint64_t a2_c__raw = ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    int32_t v3_n = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x40ULL)))))));
    if (((uint8_t)(((int32_t)(v3_n)) == ((int32_t)(((int32_t)0x1ULL))))))
    {
      REX_STORE_U32(a1_b, sw_stfs(sw_lfs(REX_LOAD_U32(a2_c))));
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    }
    (void)(({ uint32_t _c1 = a1_b; uint32_t _c2 = a2_c; int32_t _c3 = ((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x44ULL))))))))) * (uint32_t)((int32_t)(v3_n)))); ctx.r3.u64 = a1_b__raw; ctx.r4.u64 = a2_c__raw; ctx.r5.s64 = (int64_t)_c3; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82DDB320(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823452F0
extern "C" void sub_823452F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_c = (uint32_t)ctx.r5.u64;
  {
    double v3_x;
    if (((uint8_t)(((uint32_t)(a2_c)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)((v3_x = (sw_lfs(REX_LOAD_U32(a2_c)))));
    }
    else
    {
      (void)((v3_x = (sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))))));
    }
    if (sw_feq(sw_lfs(REX_LOAD_U32(a1_b)), v3_x))
    {
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x82345588
extern "C" void sub_82345588(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    int32_t v3_var_r3;
    (void)((v3_var_r3 = (int32_t)(((int32_t)0x0ULL))));
    if (((uint8_t)(((uint32_t)(a1_arg1)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)((v3_var_r3 = (int32_t)(((int32_t)0x1ULL))));
      REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(a1_arg1))));
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(v3_var_r3); return; }
  }
}
// Guest address 0x823455A8
extern "C" void sub_823455A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    int32_t v3_var_r3;
    (void)((v3_var_r3 = (int32_t)(((int32_t)0x0ULL))));
    if (((uint8_t)(((uint32_t)(a1_arg1)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)((v3_var_r3 = (int32_t)(((int32_t)0x1ULL))));
      REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(a2_arg2))));
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(v3_var_r3); return; }
  }
}
// Guest address 0x8234F3B0
extern "C" void sub_8234F3B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 8u)), (uint32_t)(int32_t)(((int32_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 8u)))))) | ((int32_t)(((int32_t)0x2ULL)))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 12u)), (uint32_t)(int32_t)(((int32_t)sw_fctiwz(a1_farg0))));
  }
}
// Guest address 0x8234F410
extern "C" void sub_8234F410(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 12u)))))); return; }
  }
}
// Guest address 0x8234F498
extern "C" void sub_8234F498(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), sw_stfs(a1_arg1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), (uint32_t)(int32_t)(((int32_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 8u)))))) | ((int32_t)(((int32_t)0x2ULL)))))));
  }
}
// Guest address 0x8234F4F8
extern "C" void sub_8234F4F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)sw_fctiwz(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 12u))))))); return; }
  }
}
// Guest address 0x8234F688
extern "C" void sub_8234F688(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v1_temp_r11;
    (void)((v1_temp_r11 = (int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x10ULL))))))))));
    if (((uint8_t)(((int32_t)(v1_temp_r11)) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      { double _rv = sw_rs(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0xCULL))))))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x8234F6B4u; sub_82DD5FF0(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
    }
    { double _rv = sw_rs(({ int32_t _c2 = ((int32_t)((((uint32_t)(0x820C3744U))))); ctx.r3.s64 = (int64_t)_c2; ctx.lr = 0x8234F6B4u; sub_82DD5FF0(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8234F778
extern "C" void sub_8234F778(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_obj0 = a0_arg0;
    REX_STORE_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_obj0) + 12u))))) + 0u)), (uint32_t)(int32_t)(((int32_t)sw_fctiwz(a1_arg1))));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 8u)), (uint32_t)(int32_t)(((int32_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_obj0) + 8u)))))) | ((int32_t)(((int32_t)0x2ULL)))))));
  }
}
// Guest address 0x8234F7F0
extern "C" void sub_8234F7F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32((((uint32_t)REX_LOAD_U32(((((uint32_t)(((a0_a0)) + (uint32_t)(((int32_t)0xCULL))))))))))))); return; }
  }
}
// Guest address 0x8234F880
extern "C" void sub_8234F880(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 12u)))), sw_stfs(a1_f));
    (void)(({ uint32_t _t1 = (((uint32_t)((a0_self) + 8u))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)(((int32_t)0x2ULL))))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
  }
}
// Guest address 0x8234F8E0
extern "C" void sub_8234F8E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)sw_fctiwz(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 12u))))) + 0u))))))); return; }
  }
}
// Guest address 0x8234F8F8
extern "C" void sub_8234F8F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 12u))))) + 0u)))); return; }
  }
}
// Guest address 0x82372008
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82372008(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82372008(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_obj = (uint32_t)ctx.r3.u64;
  const uint64_t a0_obj__raw = ctx.r3.u64;
  uint32_t a1_src = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_idx = ({ uint32_t _c1 = a0_obj; ctx.r3.u64 = a0_obj__raw; ctx.lr = 0x82372028u; sub_82376C48(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    uint32_t v3_x = ((uint32_t)REX_LOAD_U32((((uint32_t)(((uint32_t)(a0_obj)) + ((uint32_t)(((uint32_t)(((int32_t)0x60ULL))))))))));
    uint32_t v4_m = ((uint32_t)(((uint32_t)(((uint32_t)0x0ULL))) - ((uint32_t)(((uint32_t)((((uint8_t)(((uint32_t)(v3_x)) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))))))));
    uint32_t v5_base = ((uint32_t)(((uint32_t)((((uint32_t)(((uint32_t)(v3_x)) | ((uint32_t)((((uint32_t)(((uint32_t)(v4_m)) & ((uint32_t)(a0_obj)))))))))))) + ((uint32_t)((sw_shlu32((uint32_t)(v2_idx), (uint32_t)(((int32_t)0x4ULL))))))));
    if (((uint8_t)(((uint32_t)(v5_base)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      uint32_t v6_dst = v5_base;
      REX_STORE_U32(((uint32_t)((v6_dst) + 0u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a1_src) + 0u))))));
      REX_STORE_U32(((uint32_t)((v6_dst) + 4u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a1_src) + 4u))))));
      REX_STORE_U32(((uint32_t)((v6_dst) + 8u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a1_src) + 8u))))));
      REX_STORE_U32(((uint32_t)((v6_dst) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + 12u))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8237AA58
extern "C" void sub_8237AA58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    REX_STORE_U32(((uint32_t)((v1_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 40u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u))))));
  }
}
// Guest address 0x8237AA80
extern "C" void sub_8237AA80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 344u)))); return; }
  }
}
// Guest address 0x8237AB68
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_8237AB68(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_8237AB68(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_ptr = 0x820A07E0U;
    double v3_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 44u))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))) + 0u)), sw_stfs(v3_value));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))) + 0u)), sw_stfs(v3_value));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))) + 0u)), sw_stfs(v3_value));
    REX_STORE_U32(((uint32_t)((v1_self) + 12u)), sw_stfs(v3_value));
    REX_STORE_U32(((uint32_t)((v1_self) + 8u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))) + 0u))))));
    REX_STORE_U32(((uint32_t)((v1_self) + 4u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))) + 0u))))));
    REX_STORE_U32(((uint32_t)((v1_self) + 0u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))) + 0u))))));
  }
}
// Guest address 0x82384A70
extern "C" void sub_82384A70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_flags;
    double v2_value;
    (void)((v1_flags = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 344u)))))));
    if (((uint8_t)((((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(v1_flags)) & ((uint32_t)(((uint32_t)0x200000ULL)))))))) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))) && (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(v1_flags)) & ((uint32_t)(((uint32_t)0x20000000ULL)))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))))))
    {
      (void)((v2_value = (sw_lfs(REX_LOAD_U32(((uint32_t)(((0x820A07E0U)) + 248u)))))));
      REX_STORE_U32(((uint32_t)((a0_arg0) + 760u)), sw_stfs(v2_value));
      REX_STORE_U32(((uint32_t)((a0_arg0) + 756u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)(((0x8399FC10U)) + 1092u))))));
      REX_STORE_U32(((uint32_t)((a0_arg0) + 752u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((0x8399FC10U)) + 1088u))))));
    }
  }
}
// Guest address 0x82384AB8
extern "C" void sub_82384AB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    double v1_f = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2F0ULL))))))));
    if (sw_fgt(v1_f, sw_lfs(REX_LOAD_U32(((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2F4ULL))))))))); return; }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x8238D5F0
extern "C" void sub_8238D5F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_p;
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x8238D608u; sub_82417948(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)((v1_p = (uint32_t)(({ uint32_t _c2 = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x4CULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.lr = 0x8238D610u; sub_823A0BC8(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }))));
    if (((uint8_t)(((uint32_t)(v1_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1E8ULL))))), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((v1_p) + (uint32_t)(((int32_t)0x2CCULL)))))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82393A18
extern "C" void sub_82393A18(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj;
    (void)((v1_obj = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u)))))));
    REX_STORE_U32(((uint32_t)((v1_obj) + 192u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 8u))))));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0xCULL)); return; }
  }
}
// Guest address 0x82397E30
extern "C" void sub_82397E30(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82397E48u; sub_8239CD20(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x82397E50u; sub_82384528(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82398950
extern "C" void sub_82398950(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82398968u; sub_8239CE48(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x82398970u; sub_82384528(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82399E10
extern "C" void sub_82399E10(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82399E28u; sub_82374CA8(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x82399E30u; sub_82384528(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8239ABE8
extern "C" void sub_8239ABE8(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8239AC00u; sub_823754A0(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8239AC08u; sub_82384528(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8239AFA8
extern "C" void sub_8239AFA8(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8239AFC0u; sub_82372A10(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8239AFC8u; sub_82384528(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8239B368
extern "C" void sub_8239B368(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8239B380u; sub_82373318(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8239B388u; sub_82384528(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8239B728
extern "C" void sub_8239B728(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8239B740u; sub_82373C20(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8239B748u; sub_82384528(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823A7F58
extern "C" void sub_823A7F58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 428u)))); return; }
  }
}
// Guest address 0x823A7F68
extern "C" void sub_823A7F68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    uint32_t v0_ptr = ((uint32_t)(0x820A07E0U));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v0_ptr) + 424u)))); return; }
  }
}
// Guest address 0x823A8358
extern "C" void sub_823A8358(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x13ULL)) * 4u)))); return; }
  }
}
// Guest address 0x823AB328
extern "C" void sub_823AB328(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_ptr2 = a1_arg1;
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 48u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 52u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 56u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 164u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))) + 0u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 160u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))) + 0u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 156u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))) + 0u))))));
  }
}
// Guest address 0x823AB580
extern "C" void sub_823AB580(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x823AB598u; sub_823AAD80(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    uint32_t v1_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xBCULL)))))));
    if (((uint8_t)(((uint32_t)(v1_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      REX_STORE_U32((((uint32_t)((v1_p) + (uint32_t)(((int32_t)0x1E4ULL))))), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xA8ULL)))))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823AD9C0
extern "C" void sub_823AD9C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xBCULL)))))));
    if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      int32_t v3_v = ((int32_t)REX_LOAD_U32((((uint32_t)((v2_p) + (uint32_t)(((int32_t)0x8ULL)))))));
      if (((uint8_t)((((uint8_t)(((int32_t)(v3_v)) != ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((uint32_t)(((uint32_t)(v3_v)))) == ((uint32_t)(a1_b))))))))
      {
        uint32_t v4_o = ((uint32_t)((a0_a) - (uint32_t)(((int32_t)0x4ULL))));
        uint32_t v5_f = ((uint32_t)REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32(v4_o))) + (uint32_t)(((int32_t)0x14ULL)))))));
        (void)(({ uint32_t _c1 = v4_o; double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u)))); int32_t _c3 = ((int32_t)0x0ULL); int32_t _c4 = ((int32_t)0x1ULL); uint32_t _f5 = v5_f; ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.r5.s64 = (int64_t)_c3; ctx.r6.s64 = (int64_t)_c4; ctx.ctr.u64 = _f5; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f5); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823B6058
extern "C" void sub_823B6058(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x9CULL))))))); return; }
  }
}
// Guest address 0x823B6060
extern "C" void sub_823B6060(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 156u)))) - sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 152u)))))); return; }
  }
}
// Guest address 0x823BCF58
extern "C" void sub_823BCF58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_dst = a0_arg0;
    uint32_t v3_src = a1_arg1;
    REX_STORE_U32(((uint32_t)((v2_dst) + 92u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_src) + 56u))))));
  }
}
// Guest address 0x823C3918
extern "C" void sub_823C3918(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_ptr = ((uint32_t)REX_LOAD_U32(a0_arg0));
    uint32_t v2_value = ((uint32_t)(0x820A07E0U));
    uint32_t v3_call = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_ptr) + 20u))));
    (void)(({ uint32_t _c1 = a0_arg0; double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_value) + 40u)))); int32_t _c3 = ((int32_t)0x1ULL); int32_t _c4 = ((int32_t)0x0ULL); uint32_t _f5 = v3_call; ctx.r3.u64 = a0_arg0__raw; ctx.f1.f64 = _c2; ctx.r5.s64 = (int64_t)_c3; ctx.r6.s64 = (int64_t)_c4; ctx.ctr.u64 = _f5; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f5); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823D7DC8
extern "C" void sub_823D7DC8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x5CULL))))))); return; }
  }
}
// Guest address 0x823DF660
extern "C" void sub_823DF660(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_vt = ((uint32_t)REX_LOAD_U32(a1_b));
    (void)(({ uint32_t _c1 = a1_b; double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x78ULL))))))); uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_vt) + (uint32_t)(((int32_t)0xCULL)) * 4u)))); ctx.r3.u64 = a1_b__raw; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823DF6C8
extern "C" void sub_823DF6C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    (void)(({ uint32_t _c1 = a1_arg1; double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 120u)))); double _c3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 124u)))); uint32_t _f4 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 0u))))) + (uint32_t)(((int32_t)0xDULL)) * 4u)))); ctx.r3.u64 = a1_arg1__raw; ctx.f1.f64 = _c2; ctx.f2.f64 = _c3; ctx.ctr.u64 = _f4; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f4); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823DF738
extern "C" void sub_823DF738(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    uint32_t v4_call = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 0u))))) + (uint32_t)(((int32_t)0xEULL)) * 4u))));
    (void)(({ uint32_t _c1 = v3_ptr; double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 120u)))); double _c3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 124u)))); double _c4 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 128u)))); uint32_t _f5 = v4_call; ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.f2.f64 = _c3; ctx.f3.f64 = _c4; ctx.ctr.u64 = _f5; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f5); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823DF7C0
extern "C" void sub_823DF7C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_obj = a0_a;
    uint32_t v3_target = a1_b;
    (void)(({ uint32_t _c1 = a1_b; double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 120u)))); double _c3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 124u)))); double _c4 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 128u)))); double _c5 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 132u)))); uint32_t _f6 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_target) + 0u))))) + (uint32_t)(((int32_t)0xFULL)) * 4u)))); ctx.r3.u64 = a1_b__raw; ctx.f1.f64 = _c2; ctx.f2.f64 = _c3; ctx.f3.f64 = _c4; ctx.f4.f64 = _c5; ctx.ctr.u64 = _f6; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f6); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823DF858
extern "C" void sub_823DF858(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  uint32_t a1_obj = (uint32_t)ctx.r4.u64;
  const uint64_t a1_obj__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 128u;  // original frame: stwu r1,-128(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_vtbl = ((uint32_t)REX_LOAD_U32(a1_obj));
    uint32_t v3_r28 = ({ uint32_t _c1 = a1_obj; double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0xA8ULL))))))); uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_vtbl) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x30ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a1_obj__raw; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.lr = 0x823DF884u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    uint32_t v4_vtbl2 = ((uint32_t)REX_LOAD_U32(a1_obj));
    uint32_t v5_r27 = ({ uint32_t _c4 = a1_obj; double _c5 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0xA4ULL))))))); uint32_t _f6 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_vtbl2) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x30ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a1_obj__raw; ctx.f1.f64 = _c5; ctx.ctr.u64 = _f6; ctx.lr = 0x823DF8A0u; REX_CALL_INDIRECT_FUNC(_f6); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    (void)(({ uint32_t _c7 = a1_obj; uint32_t _c8 = (({ uint32_t _c9 = ((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x78ULL)))); uint32_t _c10 = a1_obj; ctx.r3.u64 = (uint64_t)_c9; ctx.r4.u64 = a1_obj__raw; ctx.lr = 0x823DF8B0u; sub_82401B60(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; })); uint32_t _c11 = v5_r27; uint32_t _c12 = v3_r28; uint32_t _f13 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_vtbl) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x104ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a1_obj__raw; ctx.r4.u64 = (uint64_t)_c8; ctx.r5.u64 = (uint64_t)_c11; ctx.r6.u64 = (uint64_t)_c12; ctx.ctr.u64 = _f13; ctx.lr = 0x823DF8CCu; REX_CALL_INDIRECT_FUNC(_f13); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823E18D8
extern "C" void sub_823E18D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_vt = ((uint32_t)REX_LOAD_U32(a1_b));
    (void)(({ uint32_t _c1 = a1_b; uint64_t _c2 = ((uint64_t)REX_LOAD_U64(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0x78ULL)))))))); double _c3 = sw_lfs(REX_LOAD_U32(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0x98ULL)))))))); uint32_t _f4 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_vt) + (uint32_t)(((int32_t)0xAULL)) * 4u)))); ctx.r3.u64 = a1_b__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.ctr.u64 = _f4; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f4); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x823F3298
extern "C" void sub_823F3298(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0xA4ULL)))))))))) == ((uint32_t)(((uint32_t)0x0ULL))))))
    {
      if (sw_fne(sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0xD8ULL)))))))), sw_lfs(REX_LOAD_U32(((((uint32_t)((((uint32_t)(0x820A07E0U))) + (uint32_t)(((int32_t)0x2CULL))))))))))
      {
        { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
      }
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x823F3400
extern "C" void sub_823F3400(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    double v2_value;
    double v3_value2;
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 164u)))))) == ((uint32_t)(((uint32_t)0x0ULL))))))
    {
      (void)((v2_value = (sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u)))))));
      if (((uint8_t)(((sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 208u)))), v2_value))) && ((sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 212u)))), v2_value))))))
      {
        { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
      }
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x823F5238
extern "C" void sub_823F5238(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x19ULL)) * 4u)))); return; }
  }
}
// Guest address 0x823F5580
extern "C" void sub_823F5580(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    REX_STORE_U32(((uint32_t)((v1_obj) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 8u))))));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0xCULL)); return; }
  }
}
// Guest address 0x82402E80
extern "C" void sub_82402E80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 168u))))) + 916u)))); return; }
  }
}
// Guest address 0x82402F30
extern "C" void sub_82402F30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 168u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 1596u)))); return; }
  }
}
// Guest address 0x82402F40
extern "C" void sub_82402F40(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 168u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 920u)))); return; }
  }
}
// Guest address 0x82403AC0
extern "C" void sub_82403AC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
  }
}
// Guest address 0x82403B38
extern "C" void sub_82403B38(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 12u))))));
  }
}
// Guest address 0x82407270
extern "C" void sub_82407270(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_sub = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 168u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_sub) + 92u)))); return; }
  }
}
// Guest address 0x824125C0
extern "C" void sub_824125C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj0 = a0_arg0;
    uint32_t v3_obj1 = a1_arg1;
    int32_t v4_value0 = ((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj1) + 3104u))));
    int32_t v5_value1 = ((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj1) + 3108u))));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 3116u))))));
    int32_t v6_value2 = ((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj1) + 3112u))));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 0u)), (uint32_t)(int32_t)(v4_value0));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 4u)), (uint32_t)(int32_t)(v5_value1));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 8u)), (uint32_t)(int32_t)(v6_value2));
  }
}
// Guest address 0x824136E8
extern "C" void sub_824136E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_d = (uint32_t)ctx.r3.u64;
  uint32_t a1_s = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_d) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_s) + (uint32_t)(((int32_t)0x34ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_d) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_s) + (uint32_t)(((int32_t)0x35ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_d) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_s) + (uint32_t)(((int32_t)0x36ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_d) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xAULL)) * 4u))))));
  }
}
// Guest address 0x82419160
extern "C" void sub_82419160(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_obj = a0_arg0;
    if (sw_fne(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 272u)))), a1_farg0))
    {
      REX_STORE_U32(((uint32_t)((v2_obj) + 272u)), sw_stfs(a1_farg0));
      (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82493978(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8241B188
extern "C" void sub_8241B188(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  uint32_t a1_a1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_a1__raw = ctx.r4.u64;
  uint32_t a2_a2 = (uint32_t)ctx.r5.u64;
  const uint64_t a2_a2__raw = ctx.r5.u64;
  uint32_t a3_a3 = (uint32_t)ctx.r6.u64;
  const uint64_t a3_a3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 144u;  // original frame: stwu r1,-144(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 144u;  // r1 inside the body; frame objects live at fp+off
  {
    (void)(({ uint32_t _c1 = ((uint32_t)(fp + 80)); double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x1E0ULL))))))); double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x1E4ULL))))))); uint32_t _c4 = ((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x90ULL)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.f2.f64 = _c3; ctx.r6.u64 = (uint64_t)_c4; ctx.lr = 0x8241B1B8u; sub_82427AC8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    { uint8_t _rv = ((uint8_t)((((int32_t)(((int32_t)(({ uint32_t _c5 = a1_a1; uint32_t _c6 = ((uint32_t)(fp + 80)); uint32_t _c7 = a2_a2; uint32_t _c8 = a3_a3; ctx.r3.u64 = a1_a1__raw; ctx.r4.u64 = (uint64_t)_c6; ctx.r5.u64 = a2_a2__raw; ctx.r6.u64 = a3_a3__raw; ctx.lr = 0x8241B1CCu; sub_82774058(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }))) & ((int32_t)(((int32_t)0xFFULL)))))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.u64 = (uint64_t)(uint32_t)(uint8_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8241B1D8
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_8241B1D8(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_8241B1D8(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  int32_t a2_c = (int32_t)ctx.r5.u64;
  const uint64_t a2_c__raw = ctx.r5.u64;
  int32_t a3_d = (int32_t)ctx.r6.u64;
  const uint64_t a3_d__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 144u;  // original frame: stwu r1,-144(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 144u;  // r1 inside the body; frame objects live at fp+off
  {
    (void)(({ uint32_t _c1 = ((uint32_t)(fp + 80)); double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1E0ULL))))))); double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1E4ULL))))))); uint32_t _c4 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x90ULL)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.f2.f64 = _c3; ctx.r6.u64 = (uint64_t)_c4; ctx.lr = 0x8241B208u; sub_82427AC8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    uint32_t v4_obj = ((uint32_t)REX_LOAD_U32(a1_b));
    (void)(({ uint32_t _c5 = v4_obj; uint32_t _c6 = ((uint32_t)(fp + 80)); int32_t _c7 = a2_c; int32_t _c8 = a3_d; uint32_t _f9 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v4_obj))) + (uint32_t)(((int32_t)0x7CULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c5; ctx.r4.u64 = (uint64_t)_c6; ctx.r5.u64 = a2_c__raw; ctx.r6.u64 = a3_d__raw; ctx.ctr.u64 = _f9; ctx.lr = 0x8241B228u; REX_CALL_INDIRECT_FUNC(_f9); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8241E4A0
extern "C" void sub_8241E4A0(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8241E4B8u; sub_8239CD20(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8241E4C0u; sub_82412140(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8241E880
extern "C" void sub_8241E880(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8241E898u; sub_8239CE48(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8241E8A0u; sub_82412140(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8241F320
extern "C" void sub_8241F320(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8241F338u; sub_823744B0(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8241F340u; sub_82412140(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8241F4A0
extern "C" void sub_8241F4A0(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8241F4B8u; sub_82374CA8(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8241F4C0u; sub_82412140(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8241F620
extern "C" void sub_8241F620(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8241F638u; sub_823754A0(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8241F640u; sub_82412140(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8241FCC0
extern "C" void sub_8241FCC0(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8241FCD8u; sub_82372A10(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8241FCE0u; sub_82412140(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8241FEA0
extern "C" void sub_8241FEA0(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8241FEB8u; sub_82373318(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8241FEC0u; sub_82412140(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82420080
extern "C" void sub_82420080(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82420098u; sub_82373C20(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x824200A0u; sub_82412140(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8242D6C8
extern "C" void sub_8242D6C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 96u)), sw_stfs(a1_arg1));
    (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82493978(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8242D6D0
extern "C" void sub_8242D6D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 100u)), sw_stfs(a1_arg1));
    (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82493978(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8242D6D8
extern "C" void sub_8242D6D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 104u)), sw_stfs(a1_arg1));
    (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82493978(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8244BED8
extern "C" void sub_8244BED8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xC20ULL))))))); return; }
  }
}
// Guest address 0x8244E018
extern "C" void sub_8244E018(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 80u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 84u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 88u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 184u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 180u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 176u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -2064))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))) + 0u))))));
  }
}
// Guest address 0x8244FC00
extern "C" void sub_8244FC00(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(((int32_t)0x49ULL)) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x8244FC30u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8244FC48
extern "C" void sub_8244FC48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(((int32_t)0x4AULL)) * 4u))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _f3 = v3_f; ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x8244FC78u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824576E0
extern "C" void sub_824576E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 88u)))); return; }
  }
}
// Guest address 0x8245ED80
extern "C" void sub_8245ED80(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8245ED98u; sub_8239CD20(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8245EDA0u; sub_8244B650(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8245F7B8
extern "C" void sub_8245F7B8(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8245F7D0u; sub_8239CE48(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8245F7D8u; sub_8244B650(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8245FBC8
extern "C" void sub_8245FBC8(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x8245FBE0u; sub_823744B0(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x8245FBE8u; sub_8244B650(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824601B0
extern "C" void sub_824601B0(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x824601C8u; sub_82374CA8(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x824601D0u; sub_8244B650(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82460390
extern "C" void sub_82460390(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x824603A8u; sub_823754A0(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x824603B0u; sub_8244B650(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82460570
extern "C" void sub_82460570(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82460588u; sub_82372A10(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x82460590u; sub_8244B650(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82460750
extern "C" void sub_82460750(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82460768u; sub_82373318(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x82460770u; sub_8244B650(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82460930
extern "C" void sub_82460930(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82460948u; sub_82373C20(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x82460950u; sub_8244B650(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82466138
extern "C" void sub_82466138(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32(((((uint32_t)(((a0_p)) + (uint32_t)(((int32_t)0x12CULL)))))))))); return; }
  }
}
// Guest address 0x82466158
extern "C" void sub_82466158(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 304u)))))); return; }
  }
}
// Guest address 0x82466508
extern "C" void sub_82466508(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 296u)))))); return; }
  }
}
// Guest address 0x82466528
extern "C" void sub_82466528(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 292u)))))); return; }
  }
}
// Guest address 0x824688A8
extern "C" void sub_824688A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_data = 0x820A07E0U;
    (void)(({ uint32_t _t1 = (((uint32_t)((v1_obj) + 424u))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)0x40000000ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
    double v3_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_data) + 44u))));
    REX_STORE_U32(((uint32_t)((v1_obj) + 408u)), sw_stfs(v3_value));
    REX_STORE_U32(((uint32_t)((v1_obj) + 412u)), sw_stfs(v3_value));
    (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82468E88(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82469068
extern "C" void sub_82469068(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    double v2_value;
    uint32_t v3_ptr = a0_arg0;
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 456u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 460u))))));
    (void)((v2_value = (sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 44u)))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(v2_value));
  }
}
// Guest address 0x824691E8
extern "C" void sub_824691E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u))));
    double v3_value08 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 8u))));
    double v4_value0c = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 12u))));
    REX_STORE_U32(((uint32_t)((v2_obj) + 456u)), sw_stfs(v3_value08));
    REX_STORE_U32(((uint32_t)((v2_obj) + 460u)), sw_stfs(v4_value0c));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x10ULL)); return; }
  }
}
// Guest address 0x8246A5E8
extern "C" void sub_8246A5E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    uint32_t v0_obj = ((uint32_t)(0x820A07E0U));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v0_obj) + 180u)))); return; }
  }
}
// Guest address 0x8246B1B0
extern "C" void sub_8246B1B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj;
    uint32_t v2_data;
    double v3_value;
    (void)((v2_data = (uint32_t)(0x820A07E0U)));
    (void)((v1_obj = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 52u)))))));
    (void)((v3_value = (sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 204u)))))));
    if (sw_fgt(v3_value, sw_lfd(REX_LOAD_U64(((uint32_t)((v2_data) + 512u))))))
      { ctx.f1.f64 = v3_value; return; }
    if (((uint8_t)((((uint8_t)(((int32_t)(((int32_t)(((uint8_t)REX_LOAD_U8(((uint32_t)((v1_obj) + 216u)))))))) == ((int32_t)(((int32_t)0x9ULL)))))) || (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 236u)))))) & ((uint32_t)(((uint32_t)0x80000000ULL)))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_data) + 40u)))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_data) + 180u)))); return; }
  }
}
// Guest address 0x8247E378
extern "C" void sub_8247E378(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v0_obj = ({ ctx.lr = 0x8247E388u; sub_8247D250(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    uint32_t v1_value = ((uint32_t)REX_LOAD_U32(((uint32_t)((v0_obj) + 456u))));
    REX_STORE_U32(((uint32_t)((0x83962F98U) + 8u)), (uint32_t)(uint32_t)(v1_value));
    if (((uint8_t)(((uint32_t)(v1_value)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      uint32_t v2_word = ((uint32_t)REX_LOAD_U32(((uint32_t)((v0_obj) + 460u))));
      uint32_t v3_obj2 = v1_value;
      double v4_fvalue = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj2) + 340u))));
      REX_STORE_U32(((uint32_t)((0x83962F98U) + 0u)), sw_stfs(v4_fvalue));
      REX_STORE_U32(((uint32_t)((0x83962F98U) + 4u)), (uint32_t)(uint32_t)(sw_shru32((uint32_t)(v2_word), (uint32_t)(((int32_t)0x1FULL)))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8248D250
extern "C" void sub_8248D250(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    double v1_value = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 1124u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 508u)), (uint32_t)(uint32_t)(((uint32_t)(((uint32_t)((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 508u)))))) & ((uint32_t)(((uint32_t)(((int32_t)~(int32_t)(((int32_t)0x7E0000ULL)))))))))))) | ((uint32_t)(((uint32_t)(((int32_t)0x7A0000ULL)))))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 668u)), sw_stfs(v1_value));
    REX_STORE_U8(((uint32_t)((a0_arg0) + 144u)), (uint8_t)(uint8_t)(((uint8_t)(((int32_t)0x1ULL)))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 648u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 1128u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 696u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 1132u))))));
  }
}
// Guest address 0x8248E3F8
extern "C" void sub_8248E3F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    double v2_value;
    double v3_value2;
    (void)((v3_value2 = (sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u)))))));
    (void)((v2_value = (sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 40u)))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 0u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 4u)), sw_stfs(v3_value2));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 8u)), sw_stfs(v3_value2));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 12u)), sw_stfs(v3_value2));
  }
}
// Guest address 0x8248E4C8
extern "C" void sub_8248E4C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_out = (uint32_t)ctx.r3.u64;
  {
    double v1_a = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xAULL)) * 4u))));
    double v2_b = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x1DULL)) * 4u))));
    double v3_c = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v1_a));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v2_b));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v1_a));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(v3_c));
  }
}
// Guest address 0x8248E598
extern "C" void sub_8248E598(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    REX_STORE_U32(((uint32_t)((v1_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 40u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 40u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u))))));
  }
}
// Guest address 0x8248E7A0
extern "C" void sub_8248E7A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    REX_STORE_U32(((uint32_t)((v1_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 40u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 40u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u))))));
  }
}
// Guest address 0x824916F0
extern "C" void sub_824916F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 208u)))))); return; }
  }
}
// Guest address 0x82491710
extern "C" void sub_82491710(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 212u)))))); return; }
  }
}
// Guest address 0x82491AD8
extern "C" void sub_82491AD8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32(((((uint32_t)(((a0_p)) + (uint32_t)(((int32_t)0xC8ULL)))))))))); return; }
  }
}
// Guest address 0x82491AF8
extern "C" void sub_82491AF8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_rs((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 204u)))))); return; }
  }
}
// Guest address 0x82491DC0
extern "C" void sub_82491DC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 416u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 420u))))));
  }
}
// Guest address 0x82499670
extern "C" void sub_82499670(PPCContext& __restrict ctx, uint8_t* base) {
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  uint32_t a4_arg4 = (uint32_t)ctx.r7.u64;
  const uint64_t a4_arg4__raw = ctx.r7.u64;
  int32_t a5_arg5 = (int32_t)ctx.r8.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 144u;  // original frame: stwu r1,-144(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 144u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v6_self = a0_arg0;
    uint32_t v7_ptr = a1_arg1;
    if (((uint8_t)((((uint8_t)((((uint8_t)(((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v6_self) + 64u)))))) & ((uint32_t)(((uint32_t)(((int32_t)0x8000000ULL))))))))) != 0))) || (((uint8_t)(((int32_t)(((int32_t)(((uint8_t)REX_LOAD_U8(((uint32_t)((v6_self) + 124u)))))))) != ((int32_t)(a5_arg5)))))))) || (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v6_self) + 116u)))))) != ((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v7_ptr) + 4u))))))))))))
      { int32_t _rv = ((int32_t)0x0ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
    (void)(({ uint32_t _c1 = a1_arg1; uint32_t _c2 = ((uint32_t)(((uint32_t)((v6_self) + 112u)))); ctx.r3.u64 = a1_arg1__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x824996C4u; sub_824B65E8(ctx, base); (void)0; }));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 0u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 4u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 8u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    (void)(({ uint32_t _c3 = ((uint32_t)(((uint32_t)(fp + 80)))); uint32_t _c4 = ((uint32_t)(((uint32_t)((v6_self) + 164u)))); ctx.r3.u64 = (uint64_t)_c3; ctx.r4.u64 = (uint64_t)_c4; ctx.lr = 0x824996E0u; sub_824B6AE8(ctx, base); (void)0; }));
    (void)(({ uint32_t _c5 = a4_arg4; uint32_t _c6 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.u64 = a4_arg4__raw; ctx.r4.u64 = (uint64_t)_c6; ctx.lr = 0x824996ECu; sub_824B4F38(ctx, base); (void)0; }));
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v6_self) + 84u)))))) == ((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v6_self) + 60u))))) + 928u)))))))))
    {
      uint32_t v8_ptr2 = ((uint32_t)(((uint32_t)((v6_self) + 128u))));
      sw_stvx(base, ((uint32_t)((a2_arg2) + 0u)), sw_lvx(base, ((uint32_t)((((uint32_t)((v8_ptr2) + 0u))) + 0u))));
      sw_stvx(base, ((uint32_t)((a2_arg2) + 16u)), sw_lvx(base, ((uint32_t)((((uint32_t)((v8_ptr2) + 16u))) + 0u))));
      REX_STORE_U32(a3_arg3, (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v6_self) + 160u))))));
    }
    else
    {
      sw_stvx(base, ((uint32_t)((a2_arg2) + 0u)), sw_lvx(base, 0x8399D6F0U));
      sw_stvx(base, ((uint32_t)((a2_arg2) + 16u)), sw_lvx(base, 0x8399D6F0U));
      REX_STORE_U32(a3_arg3, (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    }
    { int32_t _rv = ((int32_t)0x1ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82499948
extern "C" void sub_82499948(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xDCULL)))))));
    double v2_t = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))));
    if (((uint8_t)(((uint32_t)(v1_p)) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      { ctx.f1.f64 = v2_t; return; }
    double v3_v = sw_lfs(REX_LOAD_U32((((uint32_t)((v1_p) + (uint32_t)(((int32_t)0x68ULL)))))));
    if (((uint8_t)!sw_fgt(v3_v, v2_t)))
      { ctx.f1.f64 = v2_t; return; }
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xD0ULL))))))) / v3_v)); return; }
  }
}
// Guest address 0x82499978
extern "C" void sub_82499978(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xDCULL)))))));
    if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      double v3_x = sw_lfs(REX_LOAD_U32((((uint32_t)(((uint32_t)(v2_p)) + ((uint32_t)(((uint32_t)(((int32_t)0x68ULL))))))))));
      double v4_c = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))));
      if (sw_fne(v3_x, v4_c))
      {
        (void)(({ uint32_t _c1 = a0_a; double _c2 = sw_rs(({ double _t3 = (v3_x); double _t4 = (a1_f); double _t5 = _t3 * _t4; _t3 != _t3 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t3) | 0x0008000000000000ull) : _t4 != _t4 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t4) | 0x0008000000000000ull) : _t5; })); int32_t _c6 = ((int32_t)0x0ULL); uint32_t _f7 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x198ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.f1.f64 = _c2; ctx.r5.s64 = (int64_t)_c6; ctx.ctr.u64 = _f7; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f7); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8249D890
extern "C" void sub_8249D890(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_vt = ((uint32_t)REX_LOAD_U32(a0_self));
    int32_t v2_bit = ((int32_t)(((uint32_t)(((uint32_t)((sw_shru32((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0xCCULL)))))))), (uint32_t)(((int32_t)0x1EULL)))))) & ((uint32_t)(((uint32_t)(((int32_t)0x1ULL)))))))));
    double v3_a = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0xC8ULL)))))));
    double v4_b = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))));
    (void)(({ uint32_t _c1 = a0_self; int32_t _c2 = v2_bit; double _c3 = v3_a; double _c4 = v4_b; uint32_t _f5 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_vt) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x138ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_self__raw; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.ctr.u64 = _f5; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f5); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8249D8E8
extern "C" void sub_8249D8E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_self = a0_arg0;
    (void)(({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x8249D900u; sub_8249FA60(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 248u)))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 208u))));
      REX_STORE_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 248u))))) + 68u)), sw_stfs(v2_value));
      double v3_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 200u))));
      REX_STORE_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 248u))))) + 92u)), sw_stfs(v3_value2));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8249DC80
extern "C" void sub_8249DC80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_ptr = 0x820A07E0U;
    uint32_t v3_ptr1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 220u))));
    double v4_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 44u))));
    if (((uint8_t)(((uint32_t)(v3_ptr1)) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      { ctx.f1.f64 = v4_value1; return; }
    double v5_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr1) + 104u))));
    if (((uint8_t)!sw_fgt(v5_value2, v4_value1)))
      { ctx.f1.f64 = v4_value1; return; }
    double v6_result = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 208u)))) / v5_value2));
    if (sw_flt(v6_result, v4_value1))
      { ctx.f1.f64 = v4_value1; return; }
    double v7_value3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 40u))));
    if (((uint8_t)!sw_flt(v6_result, v7_value3)))
      { ctx.f1.f64 = v7_value3; return; }
    { ctx.f1.f64 = v6_result; return; }
  }
}
// Guest address 0x8249F148
extern "C" void sub_8249F148(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  {
    uint32_t v3_self = a0_arg0;
    if (((uint8_t)(((int32_t)(a2_arg2)) == ((int32_t)(((int32_t)0x0ULL))))))
    {
      { ctx.f1.f64 = sw_rs(((sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 304u)))) * sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 116u))))))) + sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 116u)))))); return; }
    }
    { ctx.f1.f64 = sw_rs(((sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 308u)))) * sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 244u))))))) + sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 116u)))))); return; }
  }
}
// Guest address 0x8249FD50
extern "C" void sub_8249FD50(PPCContext& __restrict ctx, uint8_t* base) {
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t a1_out__raw = ctx.r4.u64;
  uint32_t a2_indices = (uint32_t)ctx.r5.u64;
  const uint64_t a2_indices__raw = ctx.r5.u64;
  uint32_t a3_bounds = (uint32_t)ctx.r6.u64;
  uint32_t a4_count = (uint32_t)ctx.r7.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    sw_stvx(base, ((uint32_t)((a3_bounds) + (uint32_t)(((int32_t)0x0ULL)) * 16u)), sw_lvx(base, 0x8399D6F0U));
    sw_stvx(base, ((uint32_t)((a3_bounds) + (uint32_t)(((int32_t)0x1ULL)) * 16u)), sw_lvx(base, 0x8399D6F0U));
    REX_STORE_U32(a4_count, (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    uint32_t v5_owner = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x3CULL)))))));
    uint32_t v6_asset = ((uint32_t)REX_LOAD_U32((((uint32_t)((v5_owner) + (uint32_t)(((int32_t)0x1F0ULL)))))));
    (void)(({ uint32_t _c1 = a1_out; uint32_t _c2 = a2_indices; uint32_t _c3 = (((uint32_t)((v6_asset) + (uint32_t)(((int32_t)0x94ULL))))); ctx.r3.u64 = a1_out__raw; ctx.r4.u64 = a2_indices__raw; ctx.r5.u64 = (uint64_t)_c3; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_8249FBD0(ctx, base); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824A0740
extern "C" void sub_824A0740(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v1_self) + 88u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 44u))))));
  }
}
// Guest address 0x824A6180
extern "C" void sub_824A6180(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xF8ULL)))))))); return; }
  }
}
// Guest address 0x824A7828
extern "C" void sub_824A7828(PPCContext& __restrict ctx, uint8_t* base) {
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t a1_out__raw = ctx.r4.u64;
  uint32_t a2_indices = (uint32_t)ctx.r5.u64;
  const uint64_t a2_indices__raw = ctx.r5.u64;
  uint32_t a3_bounds = (uint32_t)ctx.r6.u64;
  const uint64_t a3_bounds__raw = ctx.r6.u64;
  uint32_t a4_count = (uint32_t)ctx.r7.u64;
  const uint64_t a4_count__raw = ctx.r7.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    if (((uint8_t)((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0xE4ULL))))))))) & ((uint32_t)(((uint32_t)0x40000000ULL)))))) != 0)))
    {
      (void)(({ uint32_t _c1 = a1_out; uint32_t _c2 = ((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x130ULL)))); ctx.r3.u64 = a1_out__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x824A7864u; sub_824B65E8(ctx, base); (void)0; }));
      sw_stvx(base, ((uint32_t)((a3_bounds) + (uint32_t)(((int32_t)0x0ULL)) * 16u)), sw_lvx(base, ((uint32_t)((0x839A3A10U) + (uint32_t)(((int32_t)0x0ULL)) * 16u))));
      sw_stvx(base, ((uint32_t)((a3_bounds) + (uint32_t)(((int32_t)0x1ULL)) * 16u)), sw_lvx(base, ((uint32_t)((0x839A3A10U) + (uint32_t)(((int32_t)0x1ULL)) * 16u))));
      REX_STORE_U32(a4_count, (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    }
    else
    {
      (void)(({ uint32_t _c3 = a0_self; uint32_t _c4 = a1_out; uint32_t _c5 = a2_indices; uint32_t _c6 = a3_bounds; uint32_t _c7 = a4_count; ctx.r3.u64 = a0_self__raw; ctx.r4.u64 = a1_out__raw; ctx.r5.u64 = a2_indices__raw; ctx.r6.u64 = a3_bounds__raw; ctx.r7.u64 = a4_count__raw; ctx.lr = 0x824A78A0u; sub_824A0C90(ctx, base); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824AAF90
extern "C" void sub_824AAF90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  {
    uint32_t v3_self = a0_arg0;
    if (((uint8_t)(((int32_t)(a2_arg2)) == ((int32_t)(((int32_t)0x0ULL))))))
    {
      { ctx.f1.f64 = sw_rs(((sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 224u)))) * sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 116u))))))) + sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 116u)))))); return; }
    }
    { ctx.f1.f64 = sw_rs(((sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 228u)))) * sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 244u))))))) + sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 116u)))))); return; }
  }
}
// Guest address 0x824AD5D8
extern "C" void sub_824AD5D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xE0ULL))))))); return; }
  }
}
// Guest address 0x824AF3A8
extern "C" void sub_824AF3A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x824AF3C0u; sub_8249FB40(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    uint32_t v1_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 192u))));
    double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 40u))));
    if (sw_fne(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_ptr) + 12u)))), v2_value))
    {
      REX_STORE_U32(((uint32_t)((v1_ptr) + 12u)), sw_stfs(v2_value));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824AFBC8
extern "C" void sub_824AFBC8(PPCContext& __restrict ctx, uint8_t* base) {
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  int32_t a1_index = (int32_t)ctx.r4.u64;
  const uint64_t a1_index__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t a2_out__raw = ctx.r5.u64;
  uint32_t a3_indices = (uint32_t)ctx.r6.u64;
  const uint64_t a3_indices__raw = ctx.r6.u64;
  uint32_t a4_matrix = (uint32_t)ctx.r7.u64;
  const uint64_t a4_matrix__raw = ctx.r7.u64;
  uint32_t a5_flag = (uint32_t)ctx.r8.u64;
  const uint64_t a5_flag__raw = ctx.r8.u64;
  int32_t a6_extra = (int32_t)ctx.r9.u64;
  const uint64_t a6_extra__raw = ctx.r9.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v7_entry = ((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0xC0ULL)))))))) + (uint32_t)(a1_index) * 24u));
    uint32_t v8_object = ((uint32_t)REX_LOAD_U32(((uint32_t)((v7_entry) + 8u))));
    if (((uint8_t)((v8_object) != 0)))
    {
      if (((uint8_t)!(((uint8_t)(((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v7_entry) + 20u)))))) & ((uint32_t)(((uint32_t)0x80000000ULL))))))) != 0)))))
      {
        (void)(({ uint32_t _c1 = v8_object; uint32_t _c2 = a2_out; uint32_t _c3 = a3_indices; uint32_t _c4 = a4_matrix; uint32_t _c5 = a5_flag; int32_t _c6 = a6_extra; uint32_t _f7 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v8_object))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x174ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = a2_out__raw; ctx.r5.u64 = a3_indices__raw; ctx.r6.u64 = a4_matrix__raw; ctx.r7.u64 = a5_flag__raw; ctx.r8.u64 = a6_extra__raw; ctx.ctr.u64 = _f7; ctx.lr = 0x824AFC3Cu; REX_CALL_INDIRECT_FUNC(_f7); (void)0; }));
      }
      else
      {
        (void)(({ uint32_t _c8 = a0_self; uint32_t _c9 = a2_out; int32_t _c10 = a1_index; uint32_t _c11 = a3_indices; uint32_t _c12 = a4_matrix; uint32_t _c13 = a5_flag; int32_t _c14 = a6_extra; ctx.r3.u64 = a0_self__raw; ctx.r4.u64 = a2_out__raw; ctx.r5.u64 = a1_index__raw; ctx.r6.u64 = a3_indices__raw; ctx.r7.u64 = a4_matrix__raw; ctx.r8.u64 = a5_flag__raw; ctx.r9.u64 = a6_extra__raw; ctx.lr = 0x824AFC58u; sub_824A2488(ctx, base); (void)0; }));
      }
    }
    else
    {
      sw_stvx(base, ((uint32_t)((a4_matrix) + (uint32_t)(((int32_t)0x0ULL)) * 16u)), sw_lvx(base, ((uint32_t)((0x839A3A10U) + (uint32_t)(((int32_t)0x0ULL)) * 16u))));
      sw_stvx(base, ((uint32_t)((a4_matrix) + (uint32_t)(((int32_t)0x1ULL)) * 16u)), sw_lvx(base, ((uint32_t)((0x839A3A10U) + (uint32_t)(((int32_t)0x1ULL)) * 16u))));
      REX_STORE_U32(a5_flag, (uint32_t)(int32_t)(((int32_t)0x0ULL)));
      uint32_t v9_owner = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x3CULL)))))));
      uint32_t v10_records = ((uint32_t)REX_LOAD_U32((((uint32_t)((v9_owner) + (uint32_t)(((int32_t)0x1F0ULL)))))));
      (void)(({ uint32_t _c15 = a2_out; uint32_t _c16 = a3_indices; uint32_t _c17 = (((uint32_t)((v10_records) + (uint32_t)(((int32_t)0x94ULL))))); ctx.r3.u64 = a2_out__raw; ctx.r4.u64 = a3_indices__raw; ctx.r5.u64 = (uint64_t)_c17; ctx.lr = 0x824AFC9Cu; sub_8249FBD0(ctx, base); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824B9358
extern "C" void sub_824B9358(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 228u)), sw_stfs(a1_arg1));
    REX_STORE_U32(((uint32_t)((v2_self) + 224u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x824B93B0
extern "C" void sub_824B93B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    double v2_a = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 256u))));
    int32_t v3_idx = ((int32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 280u))));
    uint32_t v4_base = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 276u))));
    double v5_b = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)((v4_base) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(v3_idx)) * (uint32_t)((int32_t)(((int32_t)0x4ULL))))))))) - (uint32_t)(((int32_t)0x4ULL)))))));
    { ctx.f1.f64 = sw_rs((v2_a / (sw_rs((v5_b * sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 292u))))))))); return; }
  }
}
// Guest address 0x824B93E0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_824B93E0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_824B93E0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_base = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 276u))));
    int32_t v3_idx = ((int32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 280u))));
    double v4_v = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_base) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(v3_idx)) - (uint32_t)((int32_t)(((int32_t)0x1ULL)))))) * 4u))));
    double v5_c = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x124ULL)))))));
    double v6_r = sw_rs((v4_v * a1_arg1));
    REX_STORE_U32(((uint32_t)((a0_self) + 256u)), sw_stfs(sw_rs((v6_r * v5_c))));
  }
}
// Guest address 0x824C1E98
extern "C" void sub_824C1E98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_v = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x58ULL)))))));
    if (((uint8_t)(((uint32_t)(v1_v)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      { double _rv = ({ uint32_t _c1 = v1_v; ctx.r3.u64 = (uint64_t)_c1; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_824D39E8(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
    { double _rv = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u)))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824C3280
extern "C" void sub_824C3280(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_self = a0_arg0;
    uint32_t v4_ptr = a1_arg1;
    double v5_value;
    int32_t v6_result;
    (void)((v5_value = (sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 320u)))))));
    REX_STORE_U32(((uint32_t)((v4_ptr) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v4_ptr) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    if (((uint8_t)!((((uint8_t)!sw_fgt(v5_value, sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u))))))))))
    {
      if (sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 280u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 324u))))))
      {
        (void)((v6_result = (int32_t)(((int32_t)0x1ULL))));
      }
      else
      {
        (void)((v6_result = (int32_t)(((int32_t)0x0ULL))));
      }
    }
    else
    {
      (void)((v6_result = (int32_t)(((int32_t)0x0ULL))));
    }
    REX_STORE_U32(a2_arg2, (uint32_t)(int32_t)(v6_result));
  }
}
// Guest address 0x824C32C8
extern "C" void sub_824C32C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_q = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  {
    int32_t v3_v = ((int32_t)REX_LOAD_U32((((uint32_t)((a1_q) + (uint32_t)(((int32_t)0x18ULL)))))));
    double v4_f = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x14CULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u))));
    REX_STORE_U32((((uint32_t)((a1_q) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(v3_v)) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    if (sw_fgt(v4_f, sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x2CULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u))))))
    {
      if (sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x118ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x150ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u))))))
      {
        REX_STORE_U32(a2_out, (uint32_t)(int32_t)(((int32_t)0x1ULL)));
        { return; }
      }
    }
    REX_STORE_U32(a2_out, (uint32_t)(int32_t)(((int32_t)0x0ULL)));
  }
}
// Guest address 0x824CA228
extern "C" void sub_824CA228(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 156u)))); return; }
  }
}
// Guest address 0x824CF528
extern "C" void sub_824CF528(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1CULL)) * 4u)))); return; }
  }
}
// Guest address 0x824D3ED8
extern "C" void sub_824D3ED8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 396u)))); return; }
  }
}
// Guest address 0x824D7028
extern "C" void sub_824D7028(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    if (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_ptr) + 60u)))))) & ((uint32_t)(((uint32_t)(((int32_t)0x40000000ULL)))))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u)))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 40u)))); return; }
  }
}
// Guest address 0x824D7E10
extern "C" void sub_824D7E10(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_self = a0_arg0;
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 972u)))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32(((uint32_t)(((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 972u)))))) + 484u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 464u))))));
      REX_STORE_U32(((uint32_t)(((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 972u)))))) + 492u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((0x820A07E0U)) + 260u))))));
      REX_STORE_U32(((uint32_t)(((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 972u)))))) + 496u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((0x820A07E0U)) + 28u))))));
      REX_STORE_U32(((uint32_t)(((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 972u)))))) + 488u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 460u))))));
    }
    (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_8247F070(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824DB5C0
extern "C" void sub_824DB5C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = ((uint32_t)(0x820A07E0U));
    uint32_t v2_self = a0_arg0;
    double v3_a = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_ptr) + 392u))));
    double v4_b = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_ptr) + 148u))));
    REX_STORE_U32(((uint32_t)((v2_self) + 72u)), sw_stfs(v3_a));
    REX_STORE_U32(((uint32_t)((v2_self) + 76u)), sw_stfs(v4_b));
  }
}
// Guest address 0x824E07F0
extern "C" void sub_824E07F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    uint32_t v2_ptr2 = ((uint32_t)(0x820A07E0U));
    double v3_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr2) + 40u))));
    double v4_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr2) + 44u))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 60u)), sw_stfs(v3_value));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 64u)), sw_stfs(v4_value2));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
  }
}
// Guest address 0x824E0818
extern "C" void sub_824E0818(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 64u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 44u))))));
  }
}
// Guest address 0x824E0830
extern "C" void sub_824E0830(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 384u)))); return; }
  }
}
// Guest address 0x824E5C98
extern "C" void sub_824E5C98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v0_obj = ((uint32_t)REX_LOAD_U32(0x83962FBCU));
    uint32_t v1_vt = ((uint32_t)REX_LOAD_U32(v0_obj));
    (void)(({ uint32_t _c1 = v0_obj; double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); int32_t _c3 = ((int32_t)0x0ULL); uint32_t _f4 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_vt) + (uint32_t)(((int32_t)0x4ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.r5.s64 = (int64_t)_c3; ctx.ctr.u64 = _f4; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f4); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824EF730
extern "C" void sub_824EF730(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u))));
    double v3_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 40u))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 0u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 4u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 8u)), sw_stfs(v3_value2));
  }
}
// Guest address 0x824F0048
extern "C" void sub_824F0048(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 508u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 88u))))));
  }
}
// Guest address 0x824F74F8
extern "C" void sub_824F74F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1CCULL)))))));
    if (((uint8_t)(((uint32_t)(v1_o)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((v1_o) + (uint32_t)(((int32_t)0x1D8ULL))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x824F8CB8
extern "C" void sub_824F8CB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    if (((uint8_t)((((uint8_t)(((int32_t)(a1_arg1)) < ((int32_t)(((int32_t)0x0ULL)))))) || (((uint8_t)(((int32_t)(a1_arg1)) >= ((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 660u))))))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
    }
    uint32_t v3_entry = (((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 656u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x74ULL)))))))));
    if (((uint8_t)(((int32_t)(((int32_t)(((uint8_t)REX_LOAD_U8(((uint32_t)((v3_entry) + 9u)))))))) != ((int32_t)(((int32_t)0x2ULL))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 724u)))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 728u)))); return; }
  }
}
// Guest address 0x824FE050
extern "C" void sub_824FE050(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x14ULL)) * 4u)))); return; }
  }
}
// Guest address 0x824FE078
extern "C" void sub_824FE078(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_obj = a0_arg0;
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 8u))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 8u))))));
  }
}
// Guest address 0x824FE090
extern "C" void sub_824FE090(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 8u)), sw_stfs(a1_arg1));
    REX_STORE_U32(((uint32_t)((v2_self) + 4u)), (uint32_t)(int32_t)(((int32_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 4u)))))) | ((int32_t)(((int32_t)0x40000000ULL)))))));
  }
}
// Guest address 0x824FE0A8
extern "C" void sub_824FE0A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 96u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)(fp + 80)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))))));
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x50ULL)))); uint32_t _c2 = a1_b; uint32_t _c3 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = a1_b__raw; ctx.r5.u64 = (uint64_t)_c3; ctx.lr = 0x824FE0D0u; sub_8229E5A8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824FE248
extern "C" void sub_824FE248(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_c = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_p = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x8ULL))));
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((v3_p) + (uint32_t)(((int32_t)0x4ULL))))))))) == ((int32_t)(((int32_t)0x0ULL))))))
    {
      double v4_v = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))));
      REX_STORE_U32(a1_b, sw_stfs(v4_v));
      REX_STORE_U32(a2_c, sw_stfs(v4_v));
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    }
    (void)(({ uint32_t _c1 = v3_p; ctx.r3.u64 = (uint64_t)_c1; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82504468(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824FE298
extern "C" void sub_824FE298(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  uint32_t a4_arg4 = (uint32_t)ctx.r7.u64;
  {
    int32_t v5_off;
    uint32_t v6_base;
    (void)((v6_base = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 8u)))))));
    (void)((v5_off = (int32_t)(sw_shls32((int32_t)((((int32_t)((uint32_t)((int32_t)(a2_arg2)) + (uint32_t)((int32_t)((sw_shls32((int32_t)(a2_arg2), (uint32_t)(((int32_t)0x2ULL)))))))))), (uint32_t)(((int32_t)0x2ULL))))));
    REX_STORE_U32(a3_arg3, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((((uint32_t)((v6_base) + (uint32_t)(v5_off)))))) + 8u))))));
    REX_STORE_U32(a4_arg4, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((((uint32_t)((v6_base) + (uint32_t)(v5_off)))))) + 12u))))));
  }
}
// Guest address 0x824FE2C0
extern "C" void sub_824FE2C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_b = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 96u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)(fp + 80)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))))));
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x8ULL)))); double _c2 = a1_b; uint32_t _c3 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.r5.u64 = (uint64_t)_c3; ctx.lr = 0x824FE2E8u; sub_8229E5A8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824FE3D8
extern "C" void sub_824FE3D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v1_temp_r29;
    uint32_t v2_temp_r30;
    (void)((v2_temp_r30 = (uint32_t)(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x8ULL)))))));
    (void)((v1_temp_r29 = (int32_t)(({ uint32_t _c1 = v2_temp_r30; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x824FE3F4u; sub_82504390(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }))));
    (void)(({ uint32_t _c2 = v2_temp_r30; double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)(0x820A07E0U))) + (uint32_t)(((int32_t)0x2CULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x824FE40Cu; sub_8229E760(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ uint32_t _t4 = ((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x4ULL)))))); uint32_t _t5 = (uint32_t)REX_LOAD_U32(_t4); uint32_t _t6 = (uint32_t)((uint32_t)(((uint32_t)(_t5)) | ((uint32_t)(((uint32_t)0x40000000ULL))))); REX_STORE_U32(_t4, (uint32_t)_t6); _t6; }));
    { int32_t _rv = v1_temp_r29; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824FE4F0
extern "C" void sub_824FE4F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  int32_t a2_index = (int32_t)ctx.r5.u64;
  double a3_arg3 = ctx.f1.f64;
  double a4_arg4 = ctx.f2.f64;
  {
    uint32_t v5_ptr = ((uint32_t)(((uint32_t)(((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 8u)))))) + (uint32_t)(a2_index) * 20u))));
    REX_STORE_U32(((uint32_t)((v5_ptr) + 8u)), sw_stfs(a3_arg3));
    REX_STORE_U32(((uint32_t)((((uint32_t)(((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 8u)))))) + (uint32_t)(a2_index) * 20u))) + 12u)), sw_stfs(a4_arg4));
    (void)(({ uint32_t _t1 = (((uint32_t)((a0_arg0) + 4u))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)0x40000000ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
  }
}
// Guest address 0x824FE628
extern "C" void sub_824FE628(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = a0_arg0;
    if (((uint8_t)(((int32_t)(a1_arg1)) == ((int32_t)(((int32_t)0x0ULL))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 8u)))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 12u)))); return; }
  }
}
// Guest address 0x824FE680
extern "C" void sub_824FE680(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_obj = a0_arg0;
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 8u))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 12u))))));
  }
}
// Guest address 0x824FE828
extern "C" void sub_824FE828(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  int32_t a1_b = (int32_t)ctx.r4.u64;
  int32_t a2_c = (int32_t)ctx.r5.u64;
  const uint64_t a2_c__raw = ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    double v3_f = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v3_f));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v3_f));
    (void)(({ int32_t _c1 = a0_a; int32_t _c2 = ((int32_t)((uint32_t)((int32_t)(a1_b)) + (uint32_t)((int32_t)(((int32_t)0x50ULL))))); int32_t _c3 = a2_c; uint32_t _c4 = ((uint32_t)(fp + 80)); ctx.r3.u64 = a0_a__raw; ctx.r4.s64 = (int64_t)_c2; ctx.r5.u64 = a2_c__raw; ctx.r6.u64 = (uint64_t)_c4; ctx.lr = 0x824FE85Cu; sub_82308340(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }));
    { int32_t _rv = a0_a; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x824FE920
extern "C" void sub_824FE920(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = a0_arg0;
    uint32_t v3_ptr = (((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 8u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x20ULL)))))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 0u)))); return; }
  }
}
// Guest address 0x824FF3B0
extern "C" void sub_824FF3B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    double v3_value = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 44u))));
    REX_STORE_U32(a1_arg1, sw_stfs(v3_value));
    REX_STORE_U32(a2_arg2, sw_stfs(v3_value));
  }
}
// Guest address 0x824FF688
extern "C" void sub_824FF688(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 44u)))); return; }
  }
}
// Guest address 0x824FF698
extern "C" void sub_824FF698(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  int32_t a1_mode = (int32_t)ctx.r4.u64;
  {
    if (((uint8_t)(((int32_t)(a1_mode)) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint32_t v2_v; v2_v = ((uint32_t)(((uint8_t)REX_LOAD_U8(((uint32_t)(((a0_p)) + 24u))))));
      if (((uint8_t)(((int32_t)(a1_mode)) == ((int32_t)(((int32_t)0x1ULL))))))
      {
        if (((uint8_t)((((uint8_t)(((uint32_t)(v2_v)) == ((uint32_t)(((uint32_t)(((int32_t)0x1ULL)))))))) || (((uint8_t)(((uint32_t)(v2_v)) == ((uint32_t)(((uint32_t)(((int32_t)0x4ULL)))))))))))
          goto L_def;
        { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)(((a0_p)) + 12u)))); return; }
      }
      if (((uint8_t)((((uint8_t)(((uint32_t)(v2_v)) == ((uint32_t)(((uint32_t)(((int32_t)0x2ULL)))))))) || (((uint8_t)(((uint32_t)(v2_v)) == ((uint32_t)(((uint32_t)(((int32_t)0x4ULL)))))))))))
        goto L_def;
      if (((uint8_t)(((uint32_t)(v2_v)) == ((uint32_t)(((uint32_t)(((int32_t)0x3ULL))))))))
        { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)(((a0_p)) + 12u)))); return; }
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)(((a0_p)) + 16u)))); return; }
    }
    L_def:;
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)(((a0_p)) + 8u)))); return; }
  }
}
// Guest address 0x824FF808
extern "C" void sub_824FF808(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  double a2_arg2 = ctx.f1.f64;
  {
    uint32_t v3_self = a0_arg0;
    if (((uint8_t)(((int32_t)(a1_arg1)) == ((int32_t)(((int32_t)0x0ULL))))))
    {
      REX_STORE_U32(((uint32_t)((v3_self) + 8u)), sw_stfs(a2_arg2));
      (void)(({ uint32_t _t1 = (((uint32_t)((v3_self) + 4u))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)0x40000000ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
      { return; }
    }
    if (((uint8_t)(((int32_t)(a1_arg1)) == ((int32_t)(((int32_t)0x1ULL))))))
    {
      REX_STORE_U32(((uint32_t)((v3_self) + 12u)), sw_stfs(a2_arg2));
      (void)(({ uint32_t _t4 = (((uint32_t)((v3_self) + 4u))); uint32_t _t5 = (uint32_t)REX_LOAD_U32(_t4); uint32_t _t6 = (uint32_t)((uint32_t)(((uint32_t)(_t5)) | ((uint32_t)(((uint32_t)0x40000000ULL))))); REX_STORE_U32(_t4, (uint32_t)_t6); _t6; }));
      { return; }
    }
    if (((uint8_t)(((int32_t)(a1_arg1)) == ((int32_t)(((int32_t)0x2ULL))))))
    {
      REX_STORE_U32(((uint32_t)((v3_self) + 16u)), sw_stfs(a2_arg2));
    }
    (void)(({ uint32_t _t7 = (((uint32_t)((v3_self) + 4u))); uint32_t _t8 = (uint32_t)REX_LOAD_U32(_t7); uint32_t _t9 = (uint32_t)((uint32_t)(((uint32_t)(_t8)) | ((uint32_t)(((uint32_t)0x40000000ULL))))); REX_STORE_U32(_t7, (uint32_t)_t9); _t9; }));
  }
}
// Guest address 0x824FF9C8
extern "C" void sub_824FF9C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 8u))))) + (uint32_t)(a1_arg1) * 44u))) + 0u)))); return; }
  }
}
// Guest address 0x824FFEA8
extern "C" void sub_824FFEA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_self = a0_arg0;
    int32_t v2_result;
    int32_t v3_flags;
    (void)((v2_result = (int32_t)(({ uint32_t _c1 = ((uint32_t)((v1_self) + 8u)); ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x824FFEC4u; sub_82503AF0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }))));
    (void)(({ uint32_t _c2 = ((uint32_t)((v1_self) + 8u)); double _c3 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 44u)))); ctx.r3.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x824FFEDCu; sub_82503BD8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)((v3_flags = (int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u)))))));
    REX_STORE_U32(((uint32_t)((v1_self) + 4u)), (uint32_t)(int32_t)(((int32_t)(((int32_t)(v3_flags)) | ((int32_t)(((int32_t)0x40000000ULL)))))));
    { int32_t _rv = v2_result; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825018F8
extern "C" void sub_825018F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 8u))))) + (uint32_t)(a1_arg1) * 80u))) + 0u)))); return; }
  }
}
// Guest address 0x825033A0
extern "C" void sub_825033A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_self = a0_arg0;
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 28u))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 32u))))));
  }
}
// Guest address 0x8251BAF0
extern "C" void sub_8251BAF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v3_ptr = a1_arg1;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v4_obj = a0_arg0;
    uint32_t v5_table = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_obj) + 0u))));
    REX_STORE_U32(a2_arg2, sw_stfs(({ uint32_t _c1 = v4_obj; uint32_t _c2 = a1_arg1; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v5_table) + 712u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = a1_arg1__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x8251BB20u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82525C68
extern "C" void sub_82525C68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v3_v = ((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL)))))));
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(v3_v)) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    double v4_f = ({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x1CCULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82525C98u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U32(a2_out, sw_stfs(v4_f));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82525DC0
extern "C" void sub_82525DC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x1D8ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82525DF0u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82525E08
extern "C" void sub_82525E08(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x1DCULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _f3 = v3_f; ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82525E38u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82525E50
extern "C" void sub_82525E50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v3_ptr = a1_arg1;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_arg0; uint32_t _c2 = a1_arg1; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)(((((uint32_t)REX_LOAD_U32(a0_arg0)))) + 480u)))); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82525E80u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82525E98
extern "C" void sub_82525E98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x1E4ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82525EC8u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8252C778
extern "C" void sub_8252C778(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v3_v = ((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL)))))));
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(v3_v)) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    double v4_f = ({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x384ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x8252C7A8u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U32(a2_out, sw_stfs(v4_f));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8252C7C0
extern "C" void sub_8252C7C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v3_ptr = a1_arg1;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v4_obj = a0_arg0;
    REX_STORE_U32(a2_arg2, sw_stfs(({ uint32_t _c1 = a0_arg0; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v4_obj) + 0u))))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x388ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_arg0__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x8252C7F0u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8252C808
extern "C" void sub_8252C808(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32(((uint32_t)(((a1_arg1)) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)(((a1_arg1)) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_arg2, sw_stfs(({ uint32_t _c1 = a0_arg0; uint32_t _c2 = a1_arg1; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 0u))))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x38CULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x8252C838u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8252C850
extern "C" void sub_8252C850(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v3_obj = a0_arg0;
    uint32_t v4_ptr = a1_arg1;
    (void)(({ uint32_t _t2 = (((uint32_t)((v4_ptr) + 24u))); int32_t _t1 = (int32_t)REX_LOAD_U32(_t2); int32_t _t3 = ((int32_t)((uint32_t)(_t1) + 1u)); REX_STORE_U32(_t2, (uint32_t)_t3); _t3; }));
    REX_STORE_U32(a2_arg2, sw_stfs(({ uint32_t _c4 = a0_arg0; uint32_t _f5 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 0u))))) + (uint32_t)(((int32_t)0xE4ULL)) * 4u)))); ctx.r3.u64 = a0_arg0__raw; ctx.ctr.u64 = _f5; ctx.lr = 0x8252C880u; REX_CALL_INDIRECT_FUNC(_f5); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82532C08
extern "C" void sub_82532C08(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t a2_out__raw = ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v3_obj = a0_self;
    uint32_t v4_ptr = a1_arg1;
    (void)(({ uint32_t _t1 = (((uint32_t)((v4_ptr) + 24u))); int32_t _t2 = (int32_t)REX_LOAD_U32(_t1); int32_t _t3 = (int32_t)((int32_t)((uint32_t)((int32_t)(_t2)) + (uint32_t)((int32_t)(((int32_t)0x1ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
    uint32_t v5_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 0u))))) + (uint32_t)(((int32_t)0xA5ULL)) * 4u))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c4 = a0_self; uint32_t _c5 = a1_arg1; uint32_t _c6 = a2_out; uint32_t _f7 = v5_f; ctx.r3.u64 = a0_self__raw; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_out__raw; ctx.ctr.u64 = _f7; ctx.lr = 0x82532C38u; REX_CALL_INDIRECT_FUNC(_f7); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825614C0
extern "C" void sub_825614C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x234ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x825614F0u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82562A00
extern "C" void sub_82562A00(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32(((uint32_t)(((a1_arg1)) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)(((a1_arg1)) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_arg2, sw_stfs(({ uint32_t _c1 = a0_arg0; uint32_t _c2 = a1_arg1; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 0u))))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x4DCULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82562A30u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82563668
extern "C" void sub_82563668(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x3B0ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _f3 = v3_f; ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82563698u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82567BD0
extern "C" void sub_82567BD0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    uint32_t v4_ptr2;
    double v5_value;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    (void)((v4_ptr2 = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 20u)))))));
    (void)((v5_value = (sw_lfs(REX_LOAD_U32(((uint32_t)(((0x820A07E0U)) + 88u)))))));
    REX_STORE_U16(((uint32_t)((v4_ptr2) + 48u)), (uint16_t)(int16_t)(((int16_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((v2_self) + 292u)), sw_stfs(v5_value));
  }
}
// Guest address 0x825684B0
extern "C" void sub_825684B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_c = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_c, sw_stfs(({ ctx.lr = 0x825684D4u; sub_824D39E8(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825726A8
extern "C" void sub_825726A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v3_vt = ((uint32_t)REX_LOAD_U32(a0_a));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_vt) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x150ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x825726D8u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825726F0
extern "C" void sub_825726F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(((int32_t)0x55ULL)) * 4u))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _f3 = v3_f; ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82572720u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82572738
extern "C" void sub_82572738(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(((int32_t)0x56ULL)) * 4u))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _f3 = v3_f; ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82572768u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825729A0
extern "C" void sub_825729A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v3_ptr = a1_arg1;
    uint32_t v4_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_arg0; uint32_t _c2 = a1_arg1; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v4_obj) + 0u))))) + (uint32_t)(((int32_t)0x4CULL)) * 4u)))); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x825729D0u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82579578
extern "C" void sub_82579578(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(((int32_t)0x4DULL)) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x825795A8u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8257CD08
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_8257CD08(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_8257CD08(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)(fp + 80)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))));
    int32_t v2_cnt = ((int32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 24u))));
    uint8_t v3_idx = ((uint8_t)REX_LOAD_U8(((uint32_t)(v2_cnt))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(v2_cnt)) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 20u)))); uint32_t _c2 = a1_arg1; uint32_t _c3 = ((uint32_t)(((uint32_t)(fp + 80)))); uint32_t _f4 = ((uint32_t)REX_LOAD_U32(((uint32_t)((0x8391A948U) + (uint32_t)(v3_idx) * 4u)))); ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = (uint64_t)_c3; ctx.ctr.u64 = _f4; ctx.lr = 0x8257CD64u; REX_CALL_INDIRECT_FUNC(_f4); ctx.fpscr.DisableFlushMode(); (void)0; }));
    int32_t v4_c2 = ((int32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 24u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 188u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(fp + 80))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(v4_c2)) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825808A8
extern "C" void sub_825808A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 376u)))); return; }
  }
}
// Guest address 0x82585B40
extern "C" void sub_82585B40(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_self = ((uint32_t)(a0_arg0));
    (void)(({ ctx.lr = 0x82585B58u; sub_82585938(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)((v1_self) + 116u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))))));
    REX_STORE_U32(((uint32_t)((v1_self) + 112u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 116u))))));
    REX_STORE_U32(((uint32_t)((v1_self) + 108u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 112u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8258CBF0
extern "C" void sub_8258CBF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    { double _rv = sw_rs((({ ctx.lr = 0x8258CC08u; sub_82661E58(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }) * sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x244ULL))))))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8258D218
extern "C" void sub_8258D218(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x8399FC10U) + 1116u)))); return; }
  }
}
// Guest address 0x8258D228
extern "C" void sub_8258D228(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x8399FC10U) + 1120u)))); return; }
  }
}
// Guest address 0x8258D238
extern "C" void sub_8258D238(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x8399FC10U) + 1124u)))); return; }
  }
}
// Guest address 0x8258D248
extern "C" void sub_8258D248(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x8399FC10U) + 1128u)))); return; }
  }
}
// Guest address 0x825947E0
extern "C" void sub_825947E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    double v1_ret;
    (void)((v1_ret = (sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 44u)))))));
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x8399FC10U)))) + 948u)))))) != ((uint32_t)(((uint32_t)0x0ULL))))))
    {
      (void)((v1_ret = (sw_lfs(REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 1244u)))))));
    }
    { ctx.f1.f64 = v1_ret; return; }
  }
}
// Guest address 0x8259CA20
extern "C" void sub_8259CA20(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x14CULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x825A3330
extern "C" void sub_825A3330(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    double v1_before = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x150ULL)))))));
    (void)(({ uint32_t _c1 = a0_self; ctx.r3.u64 = a0_self__raw; ctx.lr = 0x825A3350u; sub_826AAC38(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    if (sw_fne(sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x150ULL))))))), v1_before))
    {
      uint32_t v2_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x180ULL)))))));
      if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        (void)(({ uint32_t _c2 = v2_p; ctx.r3.u64 = (uint64_t)_c2; ctx.lr = 0x825A336Cu; sub_82263F40(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825A6BA8
extern "C" void sub_825A6BA8(PPCContext& __restrict ctx, uint8_t* base) {
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v4_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 40u))));
    (void)(({ uint32_t _c1 = v4_ptr; uint32_t _c2 = a0_arg0; double _c3 = a1_arg1; int32_t _c4 = a2_arg2; int32_t _c5 = a3_arg3; uint32_t _f6 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)(((v4_ptr)) + 0u))))) + (uint32_t)(((int32_t)0x4EULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = a0_arg0__raw; ctx.f1.f64 = _c3; ctx.r6.u64 = a2_arg2__raw; ctx.r7.u64 = a3_arg3__raw; ctx.ctr.u64 = _f6; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f6); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825A7638
extern "C" void sub_825A7638(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_ptr = 0x820A07E0U;
    double v3_result = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 44u))));
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 108u)))))) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      (void)((v3_result = (sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 104u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 108u)))))) * (uint32_t)((int32_t)(((int32_t)0x2CULL))))))))) - (uint32_t)(((int32_t)0x2CULL))))))))));
    }
    { ctx.f1.f64 = v3_result; return; }
  }
}
// Guest address 0x825A7668
extern "C" void sub_825A7668(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  {
    if (((uint8_t)((((uint8_t)(((int32_t)(a1_i)) >= ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((int32_t)(a1_i)) < ((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x6CULL)))))))))))))))
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x68ULL)))))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_i)) * (uint32_t)((int32_t)(((int32_t)0x2CULL))))))))))); return; }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x825ABFD8
extern "C" void sub_825ABFD8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t a0_p__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x68ULL)))); double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x78ULL))))))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.lr = 0x825ABFF8u; sub_8229E760(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    int32_t v1_obj = ((int32_t)REX_LOAD_U32(0x83974850U));
    (void)(({ int32_t _c3 = v1_obj; int32_t _c4 = ((int32_t)0x24ULL); uint32_t _c5 = a0_p; uint32_t _f6 = ((uint32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)(v1_obj)))))) + (uint32_t)((int32_t)(((int32_t)0x14ULL)))))))))))); ctx.r3.s64 = (int64_t)_c3; ctx.r4.s64 = (int64_t)_c4; ctx.r5.u64 = a0_p__raw; ctx.ctr.u64 = _f6; ctx.lr = 0x825AC018u; REX_CALL_INDIRECT_FUNC(_f6); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825AC9F0
extern "C" void sub_825AC9F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x68ULL)))); double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x78ULL))))))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.lr = 0x825ACA10u; sub_82503BD8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ uint32_t _c3 = ((uint32_t)REX_LOAD_U32(0x83974850U)); int32_t _c4 = ((int32_t)0x24ULL); uint32_t _c5 = a0_a; uint32_t _f6 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)REX_LOAD_U32(0x83974850U))))) + (uint32_t)(((int32_t)0x5ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c3; ctx.r4.s64 = (int64_t)_c4; ctx.r5.u64 = a0_a__raw; ctx.ctr.u64 = _f6; ctx.lr = 0x825ACA30u; REX_CALL_INDIRECT_FUNC(_f6); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825ACA98
extern "C" void sub_825ACA98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    uint32_t v2_ptr2 = ((uint32_t)(0x820A07E0U));
    int32_t v3_index = ((int32_t)REX_LOAD_U32(((uint32_t)((v1_ptr) + 108u))));
    double v4_result = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr2) + 44u))));
    if (((uint8_t)(((int32_t)(v3_index)) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      (void)((v4_result = (sw_lfs(REX_LOAD_U32(((uint32_t)((((int32_t)((uint32_t)((int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_ptr) + 104u)))))) + (uint32_t)((int32_t)(((int32_t)((uint32_t)((int32_t)(v3_index)) * (uint32_t)((int32_t)(((int32_t)0x38ULL))))))))))) - (uint32_t)((int32_t)(((int32_t)0x38ULL)))))))))))));
    }
    { ctx.f1.f64 = v4_result; return; }
  }
}
// Guest address 0x825ACAC8
extern "C" void sub_825ACAC8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  {
    if (((uint8_t)((((uint8_t)(((int32_t)(a1_i)) >= ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((int32_t)(a1_i)) < ((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x6CULL)))))))))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x68ULL)))))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_i)) * (uint32_t)((int32_t)(((int32_t)0x38ULL))))))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x825ACD78
extern "C" void sub_825ACD78(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x68ULL)))); double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x78ULL))))))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.lr = 0x825ACD98u; sub_825B9868(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(0x83974850U));
    (void)(({ uint32_t _c3 = v1_obj; int32_t _c4 = ((int32_t)0x24ULL); uint32_t _c5 = a0_a; uint32_t _f6 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v1_obj))) + (uint32_t)(((int32_t)0x5ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c3; ctx.r4.s64 = (int64_t)_c4; ctx.r5.u64 = a0_a__raw; ctx.ctr.u64 = _f6; ctx.lr = 0x825ACDB8u; REX_CALL_INDIRECT_FUNC(_f6); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825ACE70
extern "C" void sub_825ACE70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  int32_t a1_idx = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_p = ((uint32_t)REX_LOAD_U32(((uint32_t)((a2_arg2) + 68u))));
    if (((uint8_t)(((uint32_t)(v3_p)) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    if (((uint8_t)(((int32_t)(a1_idx)) < ((int32_t)(((int32_t)0x0ULL))))))
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    if (((uint8_t)(((int32_t)(a1_idx)) >= ((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 108u)))))))))
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    double v4_v = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u))));
    uint32_t v5_elem = (((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 104u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_idx)) * (uint32_t)((int32_t)(((int32_t)0x14ULL)))))))));
    REX_STORE_U32(((uint32_t)((v5_elem) + 4u)), sw_stfs(v4_v));
    (void)(({ uint32_t _c1 = ((uint32_t)(((uint32_t)((a0_self) + 104u)))); double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_self) + 120u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_8229E760(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825AD050
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_825AD050(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_825AD050(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 40u))));
    uint32_t v2_result = ({ uint32_t _c1 = v1_obj; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 0u))))) + (uint32_t)(((int32_t)0x49ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x825AD078u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    if (((uint8_t)((((uint8_t)(((uint32_t)(v2_result)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))) && (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 68u)))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))))))
    {
      REX_STORE_U32(((uint32_t)((a0_self) + 72u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 68u))))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825AE300
extern "C" void sub_825AE300(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  {
    if (((uint8_t)((((uint8_t)(((int32_t)(a1_i)) >= ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((int32_t)(a1_i)) < ((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x6CULL)))))))))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x68ULL)))))))) + (uint32_t)((sw_shls32((int32_t)((((int32_t)((uint32_t)((int32_t)(a1_i)) + (uint32_t)((int32_t)(((int32_t)((uint32_t)((int32_t)(a1_i)) * (uint32_t)((int32_t)(((int32_t)0x2ULL))))))))))), (uint32_t)(((int32_t)0x2ULL)))))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u)))); return; }
  }
}
// Guest address 0x825AE9F0
extern "C" void sub_825AE9F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  {
    if (((uint8_t)((((uint8_t)(((int32_t)(a1_i)) >= ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((int32_t)(a1_i)) < ((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x6CULL)))))))))))))))
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x68ULL)))))))) + (uint32_t)((sw_shls32((int32_t)((((int32_t)((uint32_t)((int32_t)(a1_i)) + (uint32_t)((int32_t)((sw_shls32((int32_t)(a1_i), (uint32_t)(((int32_t)0x2ULL)))))))))), (uint32_t)(((int32_t)0x2ULL)))))))))); return; }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x825AFB70
extern "C" void sub_825AFB70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_ptr = ((uint32_t)REX_LOAD_U32(0x83989594U));
    uint32_t v3_ptr2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 80u))));
    uint32_t v4_ptr3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr2) + 60u))));
    uint32_t v5_ptr4 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr3) + 0u))));
    REX_STORE_U32(((uint32_t)((v1_self) + 60u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr4) + 1180u))))));
  }
}
// Guest address 0x825AFB90
extern "C" void sub_825AFB90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    double v1_value = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 60u))));
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32(0x83989594U));
    uint32_t v3_q = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_p) + 80u))));
    uint32_t v4_r = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_q) + 60u))));
    uint32_t v5_s = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_r) + 0u))));
    REX_STORE_U32(((uint32_t)((v5_s) + 1180u)), sw_stfs(v1_value));
  }
}
// Guest address 0x825AFC60
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_825AFC60(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_825AFC60(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_ptr;
    uint32_t v3_ptr2;
    uint32_t v4_ptr3;
    uint32_t v5_ptr4;
    (void)(({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x825AFC78u; sub_825A6530(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)((v2_ptr = (uint32_t)(({ uint32_t _c2 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x825AFC80u; sub_825AFBB0(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }))));
    if (((uint8_t)(((uint32_t)(v2_ptr)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)((v3_ptr2 = (uint32_t)(((uint32_t)REX_LOAD_U32(0x83989594U)))));
      (void)((v4_ptr3 = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr2) + 80u)))))));
      (void)((v5_ptr4 = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr3) + 60u)))))))));
      REX_STORE_U32(((uint32_t)((v1_self) + 60u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr4) + 1180u))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825AFE10
extern "C" void sub_825AFE10(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    if (((uint8_t)((((uint8_t)(((int32_t)(a1_arg1)) >= ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((int32_t)(a1_arg1)) < ((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 148u))))))))))))
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 144u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x7ULL)))))) * 4u)))); return; }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)(((0x820A07E0U)) + 44u)))); return; }
  }
}
// Guest address 0x825B12C8
extern "C" void sub_825B12C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_self = a0_arg0;
    (void)(({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x825B12E0u; sub_825A6530(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    uint32_t v2_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 40u))));
    uint32_t v3_ptr2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 40u))));
    double v4_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 340u))));
    REX_STORE_U32(((uint32_t)((v1_self) + 60u)), sw_stfs(v4_value));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825B1490
extern "C" void sub_825B1490(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  {
    if (((uint8_t)((((uint8_t)(((int32_t)(a1_i)) >= ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((int32_t)(a1_i)) < ((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x80ULL)))))))))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x7CULL)))))))) + (uint32_t)((sw_shls32((int32_t)(a1_i), (uint32_t)(((int32_t)0x4ULL)))))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x825B3B38
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_825B3B38(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_825B3B38(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    (void)(({ ctx.lr = 0x825B3B58u; sub_825A6530(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    if (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 116u)))))) & ((uint32_t)(((uint32_t)0x8000000ULL)))))))) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32(((uint32_t)((v2_self) + 64u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 40u))))) + 40u))))) + 340u))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825B4A90
extern "C" void sub_825B4A90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  {
    if (((uint8_t)((((uint8_t)(((int32_t)(a1_i)) >= ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((int32_t)(a1_i)) < ((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x78ULL)))))))))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x74ULL)))))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_i)) * (uint32_t)((int32_t)(((int32_t)0x1CULL))))))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x825B6B10
extern "C" void sub_825B6B10(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    if (((uint8_t)((((uint8_t)(((int32_t)(a1_arg1)) >= ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((int32_t)(a1_arg1)) < ((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 108u))))))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 104u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x2ULL)))))) * 4u)))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x825C07A0
extern "C" void sub_825C07A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_idx = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint8_t v3_value = ((uint8_t)(a2_arg2));
    uint32_t v4_elem_a = (((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 44u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_idx)) * (uint32_t)((int32_t)(((int32_t)0x2CULL)))))))));
    REX_STORE_U8(((uint32_t)((v4_elem_a) + 40u)), (uint8_t)(uint8_t)(v3_value));
    (void)(({ uint32_t _c1 = ((uint32_t)(((uint32_t)((a0_arg0) + 44u)))); double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 96u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.lr = 0x825C07D0u; sub_82503BD8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    uint32_t v5_elem_b = (((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 60u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_idx)) * (uint32_t)((int32_t)(((int32_t)0x2CULL)))))))));
    REX_STORE_U8(((uint32_t)((v5_elem_b) + 40u)), (uint8_t)(uint8_t)(v3_value));
    (void)(({ uint32_t _c3 = ((uint32_t)(((uint32_t)((a0_arg0) + 60u)))); double _c4 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 100u)))); ctx.r3.u64 = (uint64_t)_c3; ctx.f1.f64 = _c4; ctx.lr = 0x825C07D0u; sub_82503BD8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C0C80
extern "C" void sub_825C0C80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_b = (int32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_p = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL))));
    (void)(({ uint32_t _c1 = v2_p; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x825C0CA0u; sub_82503F18(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ uint32_t _c2 = v2_p; double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x825C0CACu; sub_8229E760(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ uint32_t _c4 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x44ULL)))); int32_t _c5 = a1_b; ctx.r3.u64 = (uint64_t)_c4; ctx.r4.u64 = a1_b__raw; ctx.lr = 0x825C0CB8u; sub_825BA3A8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C0CC0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_825C0CC0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_825C0CC0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_b = (int32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  double a2_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 128u;  // original frame: stwu r1,-128(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v3_t = ({ int32_t _c1 = ((int32_t)((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL))))))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x825C0CE8u; sub_82504390(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; });
    (void)(({ int32_t _c2 = ((int32_t)((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL))))))); double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x825C0CF8u; sub_8229E760(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ int32_t _c4 = ((int32_t)((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x44ULL))))))); int32_t _c5 = a1_b; double _c6 = a2_f; ctx.r3.s64 = (int64_t)_c4; ctx.r4.u64 = a1_b__raw; ctx.f1.f64 = _c6; ctx.lr = 0x825C0D08u; sub_8259E738(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    { int32_t _rv = v3_t; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C0D50
extern "C" void sub_825C0D50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 44u))))) + (uint32_t)(a1_arg1) * 20u))) + 0u)))); return; }
  }
}
// Guest address 0x825C0D68
extern "C" void sub_825C0D68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 44u))))) + (uint32_t)(a2_arg2) * 20u))) + 4u)))); return; }
  }
}
// Guest address 0x825C0DE0
extern "C" void sub_825C0DE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_c = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_p = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL))));
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((v3_p) + (uint32_t)(((int32_t)0x4ULL))))))))) == ((int32_t)(((int32_t)0x0ULL))))))
    {
      double v4_v = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))));
      REX_STORE_U32(a1_b, sw_stfs(v4_v));
      REX_STORE_U32(a2_c, sw_stfs(v4_v));
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    }
    (void)(({ uint32_t _c1 = v3_p; ctx.r3.u64 = (uint64_t)_c1; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82504468(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C0E30
extern "C" void sub_825C0E30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  int32_t a2_index = (int32_t)ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  uint32_t a4_arg4 = (uint32_t)ctx.r7.u64;
  {
    uint32_t v5_base = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 44u))));
    int32_t v6_off = sw_shls32((int32_t)((((int32_t)((uint32_t)((int32_t)(a2_index)) + (uint32_t)((int32_t)((sw_shls32((int32_t)(a2_index), (uint32_t)(((int32_t)0x2ULL)))))))))), (uint32_t)(((int32_t)0x2ULL)));
    REX_STORE_U32(a3_arg3, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((((uint32_t)((v5_base) + (uint32_t)(v6_off)))))) + 8u))))));
    REX_STORE_U32(a4_arg4, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((((uint32_t)((v5_base) + (uint32_t)(v6_off)))))) + 12u))))));
  }
}
// Guest address 0x825C0E58
extern "C" void sub_825C0E58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 96u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v2_ptr = 0x820A07E0U;
    REX_STORE_U32(((uint32_t)(fp + 80)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 44u))))));
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2CULL)))); double _c2 = a1_arg1; uint32_t _c3 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.r5.u64 = (uint64_t)_c3; ctx.lr = 0x825C0E80u; sub_8229E5A8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C0F00
extern "C" void sub_825C0F00(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v1_temp_r31;
    (void)((v1_temp_r31 = (int32_t)(((int32_t)((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2CULL))))))))));
    (void)(({ int32_t _c1 = v1_temp_r31; ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x825C0F24u; sub_82503F18(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c2 = v1_temp_r31; double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x825C0F30u; sub_8229E760(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C0F48
extern "C" void sub_825C0F48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v1_temp_r29;
    int32_t v2_temp_r31;
    (void)((v2_temp_r31 = (int32_t)(((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0x2CULL))))))));
    (void)((v1_temp_r29 = (int32_t)(({ int32_t _c1 = v2_temp_r31; ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x825C0F64u; sub_82504390(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }))));
    (void)(({ int32_t _c2 = v2_temp_r31; double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0x3CULL))))))))))); ctx.r3.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x825C0F74u; sub_8229E760(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    { int32_t _rv = v1_temp_r29; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C0F80
extern "C" void sub_825C0F80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  int32_t a2_i = (int32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL)))))));
    REX_STORE_U32((((uint32_t)((((uint32_t)((v3_p) + (uint32_t)((sw_shls32((int32_t)((((int32_t)((uint32_t)((int32_t)(a2_i)) + (uint32_t)((int32_t)(((int32_t)((uint32_t)((int32_t)(a2_i)) * (uint32_t)((int32_t)(((int32_t)0x4ULL))))))))))), (uint32_t)(((int32_t)0x2ULL)))))))) + (uint32_t)(((int32_t)0x4ULL))))), sw_stfs(a1_f));
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL)))); double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_8229E760(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C0FA8
extern "C" void sub_825C0FA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  int32_t a2_v = (int32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_base = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL)))))));
    uint32_t v4_p = ((uint32_t)((v3_base) + (uint32_t)(((int32_t)((uint32_t)((int32_t)((((int32_t)((uint32_t)((int32_t)(a1_i)) + (uint32_t)((int32_t)(((int32_t)((uint32_t)((int32_t)(a1_i)) * (uint32_t)((int32_t)(((int32_t)0x4ULL)))))))))))) * (uint32_t)((int32_t)(((int32_t)0x4ULL))))))));
    REX_STORE_U8(((uint32_t)((v4_p) + (uint32_t)(((int32_t)0x10ULL)))), (uint8_t)(int8_t)(((int8_t)(a2_v))));
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL)))); double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_8229E760(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C0FD0
extern "C" void sub_825C0FD0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  int32_t a2_index = (int32_t)ctx.r5.u64;
  double a3_arg3 = ctx.f2.f64;
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 44u))))) + (uint32_t)(a2_index) * 20u))) + 8u)), sw_stfs(a1_arg1));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 44u))))) + (uint32_t)(a2_index) * 20u))) + 12u)), sw_stfs(a3_arg3));
  }
}
// Guest address 0x825C1348
extern "C" void sub_825C1348(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v2_temp_r31;
    (void)((v2_temp_r31 = (int32_t)(((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0x2CULL))))))));
    (void)(({ int32_t _c1 = v2_temp_r31; int32_t _c2 = a1_arg1; int32_t _c3 = ((int32_t)0x1ULL); ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = a1_arg1__raw; ctx.r5.s64 = (int64_t)_c3; ctx.lr = 0x825C1370u; sub_82503E78(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c4 = v2_temp_r31; double _c5 = sw_lfs(REX_LOAD_U32(((uint32_t)((((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0x3CULL)))))))))); ctx.r3.s64 = (int64_t)_c4; ctx.f1.f64 = _c5; ctx.lr = 0x825C137Cu; sub_82503BD8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C1398
extern "C" void sub_825C1398(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_p = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL))));
    int32_t v2_r = ({ uint32_t _c1 = v1_p; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x825C13B4u; sub_82503AF0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; });
    (void)(({ uint32_t _c2 = v1_p; double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x825C13C4u; sub_82503BD8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    { int32_t _rv = v2_r; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C1418
extern "C" void sub_825C1418(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  int8_t a2_arg2 = (int8_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_self = a0_arg0;
    REX_STORE_U8(((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_self) + 44u))))) + (uint32_t)(a1_arg1) * 44u))) + 40u)), (uint8_t)(int8_t)(a2_arg2));
    (void)(({ int32_t _c1 = ((int32_t)(((uint32_t)(((uint32_t)((v3_self) + 44u)))))); double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 60u)))); ctx.r3.s64 = (int64_t)_c1; ctx.f1.f64 = _c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82503BD8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C1B30
extern "C" void sub_825C1B30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v1_temp_r31;
    (void)((v1_temp_r31 = (int32_t)(((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0x2CULL))))))));
    (void)(({ int32_t _c1 = v1_temp_r31; ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x825C1B54u; sub_825B9B98(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c2 = v1_temp_r31; double _c3 = sw_lfs(REX_LOAD_U32(((uint32_t)((((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0x3CULL)))))))))); ctx.r3.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x825C1B60u; sub_825B9868(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C1B78
extern "C" void sub_825C1B78(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v1_temp_r29;
    uint32_t v2_temp_r31;
    (void)((v2_temp_r31 = (uint32_t)(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2CULL)))))));
    (void)((v1_temp_r29 = (int32_t)(({ uint32_t _c1 = v2_temp_r31; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x825C1B94u; sub_825B9708(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }))));
    (void)(({ uint32_t _c2 = v2_temp_r31; double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x825C1BA4u; sub_825B9868(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    { int32_t _rv = v1_temp_r29; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825C1C08
extern "C" void sub_825C1C08(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  uint8_t a2_v = (uint8_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_self = a0_a;
    uint32_t v4_base = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_self) + 44u))));
    uint32_t v5_elem = (((uint32_t)((v4_base) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_i)) * (uint32_t)((int32_t)(((int32_t)0x38ULL)))))))));
    REX_STORE_U8(((uint32_t)((v5_elem) + 52u)), (uint8_t)(int8_t)(((int8_t)(a2_v))));
    (void)(({ uint32_t _c1 = ((uint32_t)(((uint32_t)((v3_self) + 44u)))); double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 60u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_825B9868(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825DA8A8
extern "C" void sub_825DA8A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_t;
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x825DA8C0u; sub_8247F638(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)((v1_t = (uint32_t)(({ uint32_t _c2 = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1C8ULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.lr = 0x825DA8C8u; sub_822A2438(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }))));
    if (((uint8_t)(((uint32_t)(v1_t)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32((((uint32_t)((v1_t) + (uint32_t)(((int32_t)0x200ULL))))), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x24ULL)))))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825DA8F8
extern "C" void sub_825DA8F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x825DA910u; sub_8247F638(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    uint32_t v1_p = ({ int32_t _c2 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1C8ULL))))))); ctx.r3.s64 = (int64_t)_c2; ctx.lr = 0x825DA918u; sub_825DD338(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    if (((uint8_t)(((uint32_t)(v1_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      double v2_v = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x24ULL)))))));
      REX_STORE_U32((((uint32_t)(((uint32_t)(v1_p)) + ((uint32_t)(((uint32_t)(((int32_t)0x200ULL)))))))), sw_stfs(v2_v));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825E8998
extern "C" void sub_825E8998(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  uint32_t a1_p = (uint32_t)ctx.r4.u64;
  const uint64_t a1_p__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 96u;  // r1 inside the body; frame objects live at fp+off
  {
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x4CULL))))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 0u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x4CULL)))))))));
      REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x58ULL)))))))));
      (void)(({ uint32_t _c1 = a1_p; uint32_t _c2 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.u64 = a1_p__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x825E89CCu; sub_825BAEE8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x825FE7A0
extern "C" void sub_825FE7A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t a0_p__raw = ctx.r3.u64;
  uint32_t a1_q = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a1_q) + (uint32_t)(((int32_t)0x50ULL))))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c1 = a0_p; uint32_t _c2 = ((uint32_t)REX_LOAD_U32((((uint32_t)((a1_q) + (uint32_t)(((int32_t)0x50ULL))))))); ctx.r3.u64 = a0_p__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82633F70(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    }
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))))));
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82615CA8
extern "C" void sub_82615CA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_temp_r11;
    (void)((v1_temp_r11 = (uint32_t)(((uint32_t)REX_LOAD_U32(((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1C8ULL)))))))))));
    if (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(v1_temp_r11)) & ((uint32_t)(((uint32_t)0x80000000ULL)))))))) != ((uint32_t)(((uint32_t)0x0ULL))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((((uint32_t)(0x820A07E0U))) + (uint32_t)(((int32_t)0x28ULL)))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((((uint32_t)(0x820A07E0U))) + (uint32_t)(((int32_t)0x2CULL)))))))); return; }
  }
}
// Guest address 0x8261CB50
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_8261CB50(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_8261CB50(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    if (((uint8_t)((((uint8_t)(((uint32_t)(((uint32_t)(({ ctx.lr = 0x8261CB70u; sub_8261C2C8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))) && (sw_fgt(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 36u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 176u)))))))))
    {
      { int32_t _rv = ((int32_t)0x1ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
    }
    { int32_t _rv = ((int32_t)0x0ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x826298A8
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_826298A8(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_826298A8(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x826298C8u; sub_8263C090(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = ((int32_t)(((uint32_t)((a0_arg0) + 12u)))); int32_t _c2 = ((int32_t)(((uint32_t)((a1_arg1) + 12u)))); ctx.r3.s64 = (int64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.lr = 0x826298D4u; sub_82379260(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 24u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 24u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 28u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 28u))))));
    { int32_t _rv = ((int32_t)(a0_arg0)); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82634880
extern "C" void sub_82634880(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_c = (uint32_t)ctx.r5.u64;
  const uint64_t a2_c__raw = ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_v = ((uint32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x2D8ULL)))))));
    if (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(v3_v)) & ((uint32_t)(((uint32_t)0x80000000ULL)))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c1 = a0_a; uint32_t _c2 = a2_c; ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a2_c__raw; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82634048(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    }
    double v4_f0 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))));
    double v5_f13 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x28ULL)))))));
    REX_STORE_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v4_f0));
    REX_STORE_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v4_f0));
    REX_STORE_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v5_f13));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8264BB80
extern "C" void sub_8264BB80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_o1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_o2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_v = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x258ULL)))))));
    if (((uint8_t)(((uint32_t)(v3_v)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32(a1_o1, sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x258ULL)))))))) + (uint32_t)(((int32_t)0x1E4ULL)))))))));
      REX_STORE_U32(a2_o2, sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x258ULL)))))))) + (uint32_t)(((int32_t)0x1E0ULL)))))))));
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    }
    (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_8247FD58(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82655D10
extern "C" void sub_82655D10(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    double v2_f = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x28ULL)))))));
    if (((uint8_t)((((uint8_t)(((uint32_t)(a1_b)) == ((uint32_t)(a0_a))))) || (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x98ULL))))))))) == ((uint32_t)(a0_a))))))))
    {
      (void)((v2_f = (sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xD0ULL)))))))) + (uint32_t)(((int32_t)0x330ULL))))))))));
    }
    { ctx.f1.f64 = v2_f; return; }
  }
}
// Guest address 0x82657E80
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82657E80(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82657E80(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    uint32_t v4_flags;
    (void)((v4_flags = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 512u)))))));
    if (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(v4_flags)) & ((uint32_t)(((uint32_t)0x40000000ULL)))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      if (((uint8_t)!((((uint8_t)!sw_fgt(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 524u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 44u))))))))))
      {
        if (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(v4_flags)) & ((uint32_t)(((uint32_t)0x20000000ULL)))))))) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
        {
          { int32_t _rv = ({ uint32_t _c1 = a1_arg1; int32_t _c2 = ((int32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 528u)))); uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 0u))))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x458ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a1_arg1__raw; ctx.r4.s64 = (int64_t)_c2; ctx.ctr.u64 = _f3; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
        }
      }
    }
    { int32_t _rv = ((int32_t)0x0ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8265F390
extern "C" void sub_8265F390(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    if (((uint8_t)(((uint32_t)(a1_arg1)) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      { return; }
    uint32_t v2_ptr0 = ((uint32_t)REX_LOAD_U32(0x83989594U));
    uint32_t v3_ptr1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr0) + 80u))));
    uint32_t v4_ptr2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr1) + 60u))));
    uint32_t v5_ptr3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr2) + 0u))));
    double v6_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr3) + 1188u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 600u)), (uint32_t)(uint32_t)(a1_arg1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 608u)), sw_stfs(v6_value));
  }
}
// Guest address 0x82660698
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82660698(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82660698(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_value;
    uint32_t v3_obj;
    (void)((v2_value = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 900u)))))));
    if (((uint8_t)(((uint32_t)(v2_value)) != ((uint32_t)(((uint32_t)0x0ULL))))))
    {
      (void)(({ uint32_t _c1 = v2_value; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x826606BCu; sub_826E9968(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
      (void)((v3_obj = (uint32_t)(((uint32_t)(({ ctx.lr = 0x826606C0u; sub_826614A0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }))))));
      if (((uint8_t)(((uint32_t)(v3_obj)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        (void)(({ uint32_t _c2 = v3_obj; double _c3 = a1_arg1; uint32_t _f4 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 0u))))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x15CULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.ctr.u64 = _f4; ctx.lr = 0x826606DCu; REX_CALL_INDIRECT_FUNC(_f4); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x826606F0
extern "C" void sub_826606F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x384ULL)))))));
    if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      uint32_t v3_q = ({ uint32_t _c1 = v2_p; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x82660714u; sub_826E9910(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
      if (((uint8_t)(((uint32_t)(v3_q)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
        REX_STORE_U32((((uint32_t)((v3_q) + (uint32_t)(((int32_t)0x84ULL))))), sw_stfs(a1_f));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82660738
extern "C" void sub_82660738(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_temp_r3;
    (void)((v2_temp_r3 = (uint32_t)(((uint32_t)REX_LOAD_U32(((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x384ULL)))))))))));
    if (((uint8_t)(((((uint8_t)(((uint32_t)(v2_temp_r3)) != ((uint32_t)(((uint32_t)0x0ULL))))))) && ((((uint8_t)(((uint32_t)(({ uint32_t _c1 = v2_temp_r3; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x8266075Cu; sub_826E9910(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }))) != ((uint32_t)(((uint32_t)0x0ULL))))))))))
    {
      (void)(({ double _c2 = a1_farg0; double _c3 = sw_lfs(REX_LOAD_U32(((((uint32_t)((((uint32_t)(0x820A07E0U))) + (uint32_t)(((int32_t)0x2CULL)))))))); ctx.f1.f64 = _c2; ctx.f2.f64 = _c3; ctx.lr = 0x82660778u; sub_826C6610(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82660BB8
extern "C" void sub_82660BB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  int32_t a1_param = (int32_t)ctx.r4.u64;
  const uint64_t a1_param__raw = ctx.r4.u64;
  double a2_value = ctx.f1.f64;
  uint32_t a3_notify = (uint32_t)ctx.r6.u64;
  double a4_time = ctx.f2.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 144u;  // original frame: stwu r1,-144(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 144u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((a0_self) + 1088u)), sw_stfs(a2_value));
    if (((uint8_t)((((uint8_t)((a3_notify) != 0))) && (((uint8_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 900u))))) != 0))))))
    {
      REX_STORE_U32(((uint32_t)(fp + 80)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
      sw_stvx(base, ((uint32_t)((((uint32_t)(fp + 96))) + 0u)), sw_lvx(base, ((uint32_t)((0x839A3A10U) + 0u))));
      sw_stvx(base, ((uint32_t)((((uint32_t)(fp + 96))) + 16u)), sw_lvx(base, ((uint32_t)((0x839A3A10U) + 16u))));
      (void)(({ uint32_t _c1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_self) + 900u)))); int32_t _c2 = a1_param; uint32_t _c3 = ((uint32_t)(((uint32_t)(fp + 96)))); uint32_t _c4 = ((uint32_t)(((uint32_t)(fp + 80)))); double _c5 = a4_time; ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = a1_param__raw; ctx.r5.u64 = (uint64_t)_c3; ctx.r6.u64 = (uint64_t)_c4; ctx.f1.f64 = _c5; ctx.lr = 0x82660C18u; sub_826E4C38(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82661DC0
extern "C" void sub_82661DC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x130ULL)))))));
    if (((uint8_t)(((uint32_t)(v1_o)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      { double _rv = sw_lfs(REX_LOAD_U32((((uint32_t)((v1_o) + (uint32_t)(((int32_t)0x208ULL))))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
    }
    uint32_t v2_t = ({ ctx.lr = 0x82661DF0u; sub_8248BF80(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    uint32_t v3_u = ({ uint32_t _c1 = v2_t; int32_t _c2 = ((int32_t)0x0ULL); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.lr = 0x82661DF8u; sub_822EA8F8(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    { double _rv = sw_lfs(REX_LOAD_U32((((uint32_t)((v3_u) + (uint32_t)(((int32_t)0x208ULL))))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82666D18
extern "C" void sub_82666D18(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 664u)))) * a1_arg1)); return; }
  }
}
// Guest address 0x8267AFD0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_8267AFD0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_8267AFD0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_obj = a0_arg0;
    uint32_t v3_tbl = 0x820A07E0U;
    double v4_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 620u))));
    double v5_bound = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_tbl) + 44u))));
    if (sw_flt(v4_value, v5_bound))
      (void)((v4_value = (v5_bound)));
    else
      if (((uint8_t)!((sw_flt(v4_value, sw_lfs(REX_LOAD_U32(((uint32_t)((v3_tbl) + 40u)))))))))
        (void)((v4_value = (sw_lfs(REX_LOAD_U32(((uint32_t)((v3_tbl) + 40u)))))));
    uint32_t v6_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 472u))));
    REX_STORE_U32(((uint32_t)((v2_obj) + 620u)), sw_stfs(v4_value));
    if (((uint8_t)((v6_ptr) != 0)))
      (void)(({ uint32_t _c1 = v6_ptr; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x8267B028u; sub_825DFB38(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ uint32_t _c2 = a0_arg0; uint32_t _c3 = a1_arg1; ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.lr = 0x8267B034u; sub_8247F070(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82686DD8
extern "C" void sub_82686DD8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_v = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1C8ULL)))))));
    if (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(v1_v)) & ((uint32_t)(((uint32_t)0x80000000ULL)))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x84ULL))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x8268D1B0
extern "C" void sub_8268D1B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 4u))));
    uint32_t v3_leaf = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_inner) + 0u))));
    REX_STORE_U32(((uint32_t)((v3_leaf) + 136u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 8u))))));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0xCULL)); return; }
  }
}
// Guest address 0x8269B800
extern "C" void sub_8269B800(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(0x83974858U));
    REX_STORE_U32(((uint32_t)((v1_obj) + 80u)), sw_stfs(a0_arg0));
  }
}
// Guest address 0x8269F6C0
extern "C" void sub_8269F6C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 120u))));
    double v2_x = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 196u))));
    double v3_y = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 200u))));
    double v4_z = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 204u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 208u)), sw_stfs(v2_x));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 212u)), sw_stfs(v3_y));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 216u)), sw_stfs(v4_z));
    (void)(({ uint32_t _t1 = (((uint32_t)((v1_obj) + 24u))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)0x80000000ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
  }
}
// Guest address 0x826A2C80
extern "C" void sub_826A2C80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 120u))));
    double v2_x = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 208u))));
    double v3_y = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 212u))));
    double v4_z = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 216u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 196u)), sw_stfs(v2_x));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 200u)), sw_stfs(v3_y));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 204u)), sw_stfs(v4_z));
    (void)(({ uint32_t _t1 = (((uint32_t)((v1_obj) + 24u))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)0x80000000ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
  }
}
// Guest address 0x826B7A40
extern "C" void sub_826B7A40(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_g = ((uint32_t)REX_LOAD_U32(0x83989594U));
    uint32_t v3_a = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_g) + 80u))));
    uint32_t v4_b = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_a) + 60u))));
    uint32_t v5_c = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_b) + 0u))));
    double v6_f = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 224u))));
    REX_STORE_U32(((uint32_t)((v1_obj) + 232u)), sw_stfs(v6_f));
    double v7_v = sw_lfs(REX_LOAD_U32(((uint32_t)((v5_c) + 1188u))));
    REX_STORE_U32(((uint32_t)((v1_obj) + 228u)), sw_stfs(v7_v));
  }
}
// Guest address 0x826BE0A0
extern "C" void sub_826BE0A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_self = a0_arg0;
    int32_t v2_ret;
    (void)((v2_ret = (int32_t)(({ ctx.lr = 0x826BE0B8u; sub_82267CA0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }))));
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 60u)))))) < ((int32_t)(v2_ret)))))
    {
      REX_STORE_U32(((uint32_t)((v1_self) + 208u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 204u))))));
    }
    (void)(({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x826BE0D4u; sub_826A8980(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x826C3498
extern "C" void sub_826C3498(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x15ULL)) * 4u)))); return; }
  }
}
// Guest address 0x826C34A0
extern "C" void sub_826C34A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x16ULL)) * 4u)))); return; }
  }
}
// Guest address 0x826D8408
extern "C" void sub_826D8408(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_c = ((uint32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x3CULL)))))));
    int32_t v3_d = ((int32_t)REX_LOAD_U32((((uint32_t)((v2_c) + (uint32_t)(((int32_t)0x4CULL)))))));
    uint64_t v4_e = ((uint64_t)REX_LOAD_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3CULL)))))));
    double v5_f = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)(0x820A07E0U))) + (uint32_t)(((int32_t)0x2CULL)))))));
    (void)(({ int32_t _c1 = v3_d; uint64_t _c2 = v4_e; double _c3 = v5_f; double _c4 = v5_f; ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_826D8218(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x826D8428
extern "C" void sub_826D8428(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  double a2_arg2 = ctx.f1.f64;
  double a3_arg3 = ctx.f2.f64;
  double a4_arg4 = ctx.f3.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ uint32_t _c1 = ((uint32_t)REX_LOAD_U32(((uint32_t)(((((uint32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 60u)))))) + 76u)))); uint64_t _c2 = ((uint64_t)REX_LOAD_U64(((uint32_t)((a0_arg0) + 68u)))); double _c3 = a2_arg2; double _c4 = a4_arg4; ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_826D8218(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x826D8440
extern "C" void sub_826D8440(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_t = ((uint32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x3CULL)))))));
    double v3_f = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))));
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((v2_t) + (uint32_t)(((int32_t)0x4CULL))))))); int64_t _c2 = ((int64_t)REX_LOAD_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x4CULL))))))); double _c3 = v3_f; double _c4 = v3_f; ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_826D8218(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x826D8968
extern "C" void sub_826D8968(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    REX_STORE_U32(((uint32_t)(((a0_arg0)) + 72u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((a2_arg2)) + 8u))))));
  }
}
// Guest address 0x826D91E8
extern "C" void sub_826D91E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = 0x820A07E0U;
    REX_STORE_U32(((uint32_t)((v2_self) + 132u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_self) + 92u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 140u)), (uint32_t)(int32_t)(a1_arg1));
    REX_STORE_U32(((uint32_t)((v2_self) + 136u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 44u))))));
    (void)(({ uint32_t _c1 = a0_arg0; int32_t _c2 = a1_arg1; int32_t _c3 = ((int32_t)0x0ULL); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.r5.s64 = (int64_t)_c3; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_826D9630(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x826F6BB0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_826F6BB0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_826F6BB0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x1CCULL)))))));
    if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c1 = v2_p; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x826F6BD4u; sub_826E9968(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      (void)((v2_p = (uint32_t)(({ ctx.lr = 0x826F6BD8u; sub_826614A0(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }))));
      if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        (void)(({ uint32_t _c2 = v2_p; double _c3 = a1_f; uint32_t _f4 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_p))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x15CULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.ctr.u64 = _f4; ctx.lr = 0x826F6BF4u; REX_CALL_INDIRECT_FUNC(_f4); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x826F6C08
extern "C" void sub_826F6C08(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1CCULL)))))));
    if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      uint32_t v3_q = ({ uint32_t _c1 = v2_p; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x826F6C2Cu; sub_826E9910(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
      if (((uint8_t)(((uint32_t)(v3_q)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        REX_STORE_U32((((uint32_t)((v3_q) + (uint32_t)(((int32_t)0x84ULL))))), sw_stfs(a1_f));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x826F6C50
extern "C" void sub_826F6C50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1CCULL)))))));
    if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      if (((uint8_t)(((uint32_t)(({ uint32_t _c1 = v2_p; ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x826F6C74u; sub_826E9910(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        (void)(({ double _c2 = a1_f; double _c3 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL))))))); ctx.f1.f64 = _c2; ctx.f2.f64 = _c3; ctx.lr = 0x826F6C90u; sub_826C6610(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82737420
extern "C" void sub_82737420(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x93ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82737428
extern "C" void sub_82737428(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x94ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82737430
extern "C" void sub_82737430(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x254ULL))))))); return; }
  }
}
// Guest address 0x827476B8
extern "C" void sub_827476B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 324u)))); return; }
  }
}
// Guest address 0x8274F938
extern "C" void sub_8274F938(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v0_a = ((uint32_t)REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32(0x83989594U))) + (uint32_t)(((int32_t)0x50ULL)))))));
    uint32_t v1_b = ((uint32_t)REX_LOAD_U32((((uint32_t)((v0_a) + (uint32_t)(((int32_t)0x3CULL)))))));
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(v1_b));
    { double _rv = sw_rs((({ uint32_t _c1 = v2_obj; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_obj))) + (uint32_t)(((int32_t)0x54ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x8274F970u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }) * sw_lfs(REX_LOAD_U32((((uint32_t)((v2_obj) + (uint32_t)(((int32_t)0x524ULL))))))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x827585B8
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_827585B8(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_827585B8(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_a; int32_t _c2 = ((int32_t)0x1ULL); ctx.r3.u64 = a0_a__raw; ctx.r4.s64 = (int64_t)_c2; ctx.lr = 0x827585D4u; sub_825858B0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32(a0_a, (uint32_t)(uint32_t)(0x82170720U));
    (void)(({ uint32_t _c3 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x827585E8u; sub_82585938(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x6CULL))))), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x28ULL)))))))));
    { uint32_t _rv = a0_a; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.u64 = (uint64_t)(uint32_t)(uint32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82758610
extern "C" void sub_82758610(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82758628u; sub_82585938(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)(((a0_arg0)) + 108u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(0x820A07E0U)))) + 40u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82759928
extern "C" void sub_82759928(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_p;
    uint32_t v2_value = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 8u))));
    uint32_t v3_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 4u))));
    uint32_t v4_next = ((uint32_t)(((uint32_t)(v2_value)) + ((uint32_t)(((uint32_t)(((int32_t)0x4ULL)))))));
    REX_STORE_U32(((uint32_t)((v1_obj) + 8u)), (uint32_t)(uint32_t)(v4_next));
    if (((uint8_t)(((uint32_t)(v4_next)) > ((uint32_t)(((uint32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))))))))))
    {
      REX_STORE_U32(((uint32_t)((v1_obj) + 8u)), (uint32_t)(uint32_t)(v2_value));
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u)))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)(((uint32_t)(((uint32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))))))) + ((uint32_t)(v2_value))))))); return; }
  }
}
// Guest address 0x82759968
extern "C" void sub_82759968(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_offset = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 8u))));
    uint32_t v3_base = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 4u))));
    uint32_t v4_new_offset = ((uint32_t)(((uint32_t)(v2_offset)) + ((uint32_t)(((uint32_t)(((int32_t)0x8ULL)))))));
    REX_STORE_U32(((uint32_t)((v1_obj) + 8u)), (uint32_t)(uint32_t)(v4_new_offset));
    if (((uint8_t)(((uint32_t)(v4_new_offset)) > ((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v3_base) + 4u)))))))))
    {
      REX_STORE_U32(((uint32_t)((v1_obj) + 8u)), (uint32_t)(uint32_t)(v2_offset));
      { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(((uint32_t)(((0x820A07E0U)) + 264u)))); return; }
    }
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_base) + 0u))))) + (uint32_t)(v2_offset)))))); return; }
  }
}
// Guest address 0x8275E888
extern "C" void sub_8275E888(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v1_obj = a0_arg0;
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 456u)))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c1 = ((uint32_t)(fp + 80)); uint32_t _c2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 456u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x8275E8B0u; sub_822625E0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 464u))));
      uint32_t v3_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 456u))));
      REX_STORE_U32(((uint32_t)((v3_inner) + 488u)), sw_stfs(v2_value));
      (void)(({ uint32_t _c3 = ((uint32_t)(fp + 80)); ctx.r3.u64 = (uint64_t)_c3; ctx.lr = 0x8275E8C4u; sub_822626A0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82768EF0
extern "C" void sub_82768EF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_obj = a0_arg0;
    (void)(({ ctx.lr = 0x82768F08u; sub_82585938(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32(((uint32_t)((v1_obj) + 116u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 40u))));
    REX_STORE_U32(((uint32_t)((v1_obj) + 108u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((v1_obj) + 112u)), sw_stfs(v2_value));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82774C78
extern "C" void sub_82774C78(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_o = ({ uint32_t _c1 = a0_self; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_self))) + (uint32_t)(((int32_t)0x87ULL)) * 4u)))); ctx.r3.u64 = a0_self__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82774C94u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    if (((uint8_t)(((uint32_t)(v1_o)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      double v2_f = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x140ULL)))))));
      (void)(({ uint32_t _c3 = v1_o; double _c4 = v2_f; uint32_t _f5 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v1_o))) + (uint32_t)(((int32_t)0x57ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c3; ctx.f1.f64 = _c4; ctx.ctr.u64 = _f5; ctx.lr = 0x82774CB8u; REX_CALL_INDIRECT_FUNC(_f5); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82780878
extern "C" void sub_82780878(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t a0_p__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_self = a0_p;
    (void)(({ uint32_t _c1 = a0_p; ctx.r3.u64 = a0_p__raw; ctx.lr = 0x82780890u; sub_82417948(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 496u)))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32(((uint32_t)(((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 496u)))))) + 488u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 488u))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x8278F100
extern "C" void sub_8278F100(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_pb = a1_b;
    uint32_t v3_pa = a0_a;
    (void)(({ uint32_t _t2 = (((uint32_t)((v2_pb) + 24u))); int32_t _t1 = (int32_t)REX_LOAD_U32(_t2); int32_t _t3 = ((int32_t)((uint32_t)(_t1) + 1u)); REX_STORE_U32(_t2, (uint32_t)_t3); _t1; }));
    uint32_t v4_p = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_pa) + 1308u))));
    if (((uint8_t)(((uint32_t)(v4_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      uint32_t v5_v = ((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v3_pa) + 1316u)))))) & ((uint32_t)(((uint32_t)0x80000000ULL)))));
      if (((uint8_t)(((uint32_t)(v5_v)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        uint32_t v6_vt = ((uint32_t)REX_LOAD_U32(v4_p));
        (void)(({ uint32_t _c4 = v4_p; double _c5 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x140ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); uint32_t _f6 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v6_vt) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x134ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = (uint64_t)_c4; ctx.f1.f64 = _c5; ctx.ctr.u64 = _f6; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f6); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82794338
extern "C" void sub_82794338(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  {
    REX_STORE_U32(0x838E9830U, sw_stfs(a0_arg0));
  }
}
// Guest address 0x82796B58
extern "C" void sub_82796B58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v1_obj = a0_arg0;
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 520u)))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c1 = ((uint32_t)(fp + 80)); uint32_t _c2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 520u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82796B80u; sub_822625E0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 528u))));
      uint32_t v3_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 520u))));
      REX_STORE_U32(((uint32_t)((v3_inner) + 488u)), sw_stfs(v2_value));
      (void)(({ uint32_t _c3 = ((uint32_t)(fp + 80)); ctx.r3.u64 = (uint64_t)_c3; ctx.lr = 0x82796B94u; sub_822626A0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x827B6418
extern "C" void sub_827B6418(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    if (((uint8_t)((((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32(a1_b))) + (uint32_t)(((int32_t)0x30ULL))))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))) && (sw_fgt(sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x50ULL))))))), sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x34ULL)) * 4u)))))))))
    {
      if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(0x8398916CU)))) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
        { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x827E7D08
extern "C" void sub_827E7D08(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))));
  }
}
// Guest address 0x827EBD18
extern "C" void sub_827EBD18(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x14ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))));
  }
}
// Guest address 0x827EBD40
extern "C" void sub_827EBD40(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 80u)))) * sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 136u)))))); return; }
  }
}
// Guest address 0x827EBE80
extern "C" void sub_827EBE80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 80u)))) * sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 308u)))))); return; }
  }
}
// Guest address 0x827EBF50
extern "C" void sub_827EBF50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 80u)))) * sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 304u)))))); return; }
  }
}
// Guest address 0x827EC020
extern "C" void sub_827EC020(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x19ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1AULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1BULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x18ULL)) * 4u))))));
  }
}
// Guest address 0x82862D38
extern "C" void sub_82862D38(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_obj = ({ uint32_t _c1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 148u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x82862D4Cu; sub_8286C1D8(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    if (((uint8_t)(((uint32_t)(v1_obj)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _t2 = (((uint32_t)((v1_obj) + 76u))); uint32_t _t3 = (uint32_t)REX_LOAD_U32(_t2); uint32_t _t4 = (uint32_t)((uint32_t)(((uint32_t)(_t3)) | ((uint32_t)(((uint32_t)(((int32_t)0x40000000ULL))))))); REX_STORE_U32(_t2, (uint32_t)_t4); _t4; }));
      double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 40u))));
      REX_STORE_U32(((uint32_t)((v1_obj) + 80u)), sw_stfs(v2_value));
      REX_STORE_U32(((uint32_t)((v1_obj) + 84u)), sw_stfs(v2_value));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82871C90
extern "C" void sub_82871C90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_idx = ((uint32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 212u))));
    uint32_t v4_table = ((uint32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 68u))));
    uint32_t v5_off = ((uint32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 208u))));
    uint32_t v6_add = ((uint32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 64u))));
    uint16_t v7_v = ((uint16_t)REX_LOAD_U16(((uint32_t)((v4_table) + (uint32_t)(v3_idx) * 2u))));
    REX_STORE_U32((((uint32_t)((a2_arg2) + (uint32_t)((((uint32_t)(((uint32_t)(v6_add)) + ((uint32_t)(((uint32_t)(((uint32_t)(((uint32_t)(v7_v)))) * ((uint32_t)(v5_off))))))))))))), sw_stfs(a0_arg0));
  }
}
// Guest address 0x82872888
extern "C" void sub_82872888(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_p = a1_arg1;
    uint32_t v4_g = ((uint32_t)REX_LOAD_U32(0x83989594U));
    uint32_t v5_idx = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_p) + 212u))));
    uint16_t v6_v = ((uint16_t)REX_LOAD_U16(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_p) + 68u))))) + (uint32_t)(v5_idx) * 2u))));
    uint32_t v7_scale = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_p) + 208u))));
    uint32_t v8_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v4_g) + 80u))))) + 60u))));
    double v9_f = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v8_obj) + 0u))))) + 1188u))));
    REX_STORE_U32((((uint32_t)((((uint32_t)((a2_arg2) + (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v3_p) + 64u)))))))) + (uint32_t)(((uint32_t)(((uint32_t)(v7_scale)) * ((uint32_t)(((uint32_t)(v6_v)))))))))), sw_stfs(v9_f));
  }
}
// Guest address 0x8288BC58
extern "C" void sub_8288BC58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 12u)))))) < ((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 12u)))))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    if (sw_fgt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    if (sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))); return; }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x82893F70
extern "C" void sub_82893F70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  {
    if (((uint8_t)(((int32_t)(a1_i)) >= ((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x70ULL))))))))))))
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x58ULL))))))); return; }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x6CULL)))))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_i)) * (uint32_t)((int32_t)(((int32_t)0x4ULL))))))))))); return; }
  }
}
// Guest address 0x82893FA8
extern "C" void sub_82893FA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  double a2_f = ctx.f1.f64;
  {
    if (((uint8_t)(((int32_t)(a1_i)) >= ((int32_t)(((int32_t)REX_LOAD_U32(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0x70ULL)))))))))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    REX_STORE_U32(((((uint32_t)((((uint32_t)REX_LOAD_U32(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0x6CULL))))))))) + (uint32_t)((((int32_t)((uint32_t)((int32_t)(a1_i)) * (uint32_t)((int32_t)(((int32_t)0x4ULL))))))))))), sw_stfs(a2_f));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
  }
}
// Guest address 0x828AA7A8
extern "C" void sub_828AA7A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_obj = ({ int32_t _c1 = ((int32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 92u)))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x828AA7BCu; sub_8286C1D8(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    if (((uint8_t)(((uint32_t)(v1_obj)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _t2 = (((uint32_t)((v1_obj) + 76u))); uint32_t _t3 = (uint32_t)REX_LOAD_U32(_t2); uint32_t _t4 = (uint32_t)((uint32_t)(((uint32_t)(_t3)) | ((uint32_t)(((uint32_t)0x40000000ULL))))); REX_STORE_U32(_t2, (uint32_t)_t4); _t4; }));
      double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 40u))));
      REX_STORE_U32(((uint32_t)((v1_obj) + 80u)), sw_stfs(v2_value));
      REX_STORE_U32(((uint32_t)((v1_obj) + 84u)), sw_stfs(v2_value));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x828C3208
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_828C3208(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_828C3208(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_v = ((uint32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x4ULL)))))));
    if (((uint8_t)(((uint32_t)(v2_v)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      uint32_t v3_p = ({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1E4ULL)))); uint32_t _c2 = v2_v; ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x828C3228u; sub_82433708(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
      if (((uint8_t)(((uint32_t)(v3_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        { double _rv = sw_lfs(REX_LOAD_U32(v3_p)); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
      }
    }
    { double _rv = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x28ULL))))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x828CDFA8
extern "C" void sub_828CDFA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x4ULL))))))); double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL))))))); ctx.r3.s64 = (int64_t)_c1; ctx.f1.f64 = _c2; ctx.lr = 0x828CDFC0u; sub_828CDFE8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    { int32_t _rv = ((int32_t)0xCULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x828D1E58
extern "C" void sub_828D1E58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u)))); uint32_t _c2 = ((uint32_t)(((uint32_t)((a0_arg0) + 8u)))); double _c3 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 20u)))); double _c4 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 24u)))); int32_t _c5 = ((int32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 28u)))); ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r7.s64 = (int64_t)_c5; ctx.lr = 0x828D1E80u; sub_828CDD70(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    { int32_t _rv = ((int32_t)0x20ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x828D5F38
extern "C" void sub_828D5F38(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1F4ULL)))))))); return; }
  }
}
// Guest address 0x828D5F40
extern "C" void sub_828D5F40(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1F8ULL))))))); return; }
  }
}
// Guest address 0x828D5F48
extern "C" void sub_828D5F48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 508u)))); return; }
  }
}
// Guest address 0x828D8C30
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_828D8C30(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_828D8C30(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_v = ((uint32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x4ULL)))))));
    if (((uint8_t)(((uint32_t)(v2_v)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      uint32_t v3_p = ({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xB4ULL)))); uint32_t _c2 = v2_v; ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x828D8C50u; sub_82433708(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
      if (((uint8_t)(((uint32_t)(v3_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        { double _rv = sw_lfs(REX_LOAD_U32(v3_p)); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
      }
    }
    { double _rv = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x28ULL))))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x828E4770
extern "C" void sub_828E4770(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = a1_arg1;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 76u)))); return; }
  }
}
// Guest address 0x828FE108
extern "C" void sub_828FE108(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x4ULL)))))));
    uint32_t v2_vt = ((uint32_t)REX_LOAD_U32(v1_obj));
    double v3_f = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x28ULL)))))));
    (void)(({ uint32_t _c1 = v1_obj; double _c2 = v3_f; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_vt) + (uint32_t)(((int32_t)0xCULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82926470
extern "C" void sub_82926470(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_ptr = a1_arg1;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + 40u))))));
  }
}
// Guest address 0x8292A5F0
extern "C" void sub_8292A5F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x38ULL)))))))))) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      if (sw_fgt(sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x34ULL)))))))), sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))))
        { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x82931F18
extern "C" void sub_82931F18(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    double v2_value;
    double v3_value2;
    (void)((v2_value = (sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 564u)))))));
    (void)((v3_value2 = (sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 672u)))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(v3_value2));
  }
}
// Guest address 0x82936560
extern "C" void sub_82936560(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_ptr2 = a1_arg1;
    double v4_value;
    REX_STORE_U32(((uint32_t)((v2_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 240u))))));
    (void)((v4_value = (sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u)))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 0u)), sw_stfs(v4_value));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 4u)), sw_stfs(v4_value));
  }
}
// Guest address 0x8293B968
extern "C" void sub_8293B968(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_data = ((uint32_t)(0x820A07E0U));
    REX_STORE_U32(((uint32_t)((v1_obj) + 1096u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_data) + 44u))))));
    (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_827AA510(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x829B3CF8
extern "C" void sub_829B3CF8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_dst = (uint32_t)ctx.r3.u64;
  uint32_t a1_src = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_dst) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_dst) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_dst) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_dst) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_dst) + 0u))) + (uint32_t)(((int32_t)0x4ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 0u))) + (uint32_t)(((int32_t)0x4ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_dst) + 0u))) + (uint32_t)(((int32_t)0x5ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 0u))) + (uint32_t)(((int32_t)0x5ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_dst) + 0u))) + (uint32_t)(((int32_t)0x6ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 0u))) + (uint32_t)(((int32_t)0x6ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_dst) + 0u))) + (uint32_t)(((int32_t)0x7ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 0u))) + (uint32_t)(((int32_t)0x7ULL)) * 4u))))));
  }
}
// Guest address 0x829DD958
extern "C" void sub_829DD958(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    if (((uint8_t)(((uint32_t)(a0_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32(a0_p, (uint32_t)(uint32_t)(0x821C7D28U));
      (void)(({ uint32_t _t1 = ((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x3CULL)))))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)0x80000000ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
      REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x4CULL))))), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x28ULL)))))))));
    }
  }
}
// Guest address 0x829DDC50
extern "C" void sub_829DDC50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 2024u)))); return; }
  }
}
// Guest address 0x82A2B338
extern "C" void sub_82A2B338(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x3B8ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _f3 = v3_f; ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82A2B368u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A30320
extern "C" void sub_82A30320(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v3_n = ((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL)))))));
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(v3_n)) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    double v4_v = ({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(((int32_t)0xF1ULL)) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82A30350u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U32(a2_out, sw_stfs(v4_v));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A30700
extern "C" void sub_82A30700(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x3E0ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82A30730u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A3CF60
extern "C" void sub_82A3CF60(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x510ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82A3CF90u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A470F8
extern "C" void sub_82A470F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x3A4ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u))));
    REX_STORE_U32(a2_out, sw_stfs(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _f3 = v3_f; ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82A47128u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A47140
extern "C" void sub_82A47140(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v3_ptr = a1_arg1;
    uint32_t v4_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 24u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 24u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    REX_STORE_U32(a2_arg2, sw_stfs(({ uint32_t _c1 = a0_arg0; uint32_t _c2 = a1_arg1; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v4_self) + 0u))))) + 936u)))); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.ctr.u64 = _f3; ctx.lr = 0x82A47170u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A4FCC8
extern "C" void sub_82A4FCC8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  double a2_farg0 = ctx.f1.f64;
  {
    int32_t v3_bits;
    REX_STORE_U32(((uint32_t)((a0_arg0) + 192u)), sw_stfs(a2_farg0));
    (void)((v3_bits = (int32_t)(((int32_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 64u)))))) & ((int32_t)(((int32_t)~(int32_t)(((int32_t)0x8000000ULL))))))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 64u)), (uint32_t)(int32_t)(((int32_t)(((int32_t)(v3_bits)) | ((int32_t)((((int32_t)(((int32_t)((sw_shls32((int32_t)(a1_arg1), (uint32_t)(((int32_t)0x1BULL)))))) & ((int32_t)(((int32_t)0x8000000ULL))))))))))));
  }
}
// Guest address 0x82A4FCE0
extern "C" void sub_82A4FCE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int8_t a1_arg1 = (int8_t)ctx.r4.u64;
  double a2_arg2 = ctx.f1.f64;
  {
    uint32_t v3_obj = a0_arg0;
    REX_STORE_U8(((uint32_t)((v3_obj) + 122u)), (uint8_t)(int8_t)(a1_arg1));
    REX_STORE_U32(((uint32_t)((v3_obj) + 116u)), sw_stfs(a2_arg2));
  }
}
// Guest address 0x82A554E8
extern "C" void sub_82A554E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_base = (uint32_t)ctx.r3.u64;
  int32_t a1_idx = (int32_t)ctx.r4.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)((a0_base) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_idx)) * (uint32_t)((int32_t)(((int32_t)0x3CULL))))))))) + (uint32_t)(((int32_t)0x7CULL))))))); return; }
  }
}
// Guest address 0x82A554F8
extern "C" void sub_82A554F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = (((uint32_t)((((uint32_t)(a0_arg0))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x3CULL)))))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 128u)))); return; }
  }
}
// Guest address 0x82A55508
extern "C" void sub_82A55508(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = (((uint32_t)((((uint32_t)(a0_arg0))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x3CULL)))))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 132u)))); return; }
  }
}
// Guest address 0x82A58738
extern "C" void sub_82A58738(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    uint32_t v2_ptr2 = ((uint32_t)(0x820A07E0U));
    double v3_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr2) + 592u))));
    double v4_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr2) + 468u))));
    double v5_value3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr2) + 44u))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 0u)), sw_stfs(v3_value));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 4u)), sw_stfs(v4_value2));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 8u)), sw_stfs(v5_value3));
  }
}
// Guest address 0x82A5CCC0
extern "C" void sub_82A5CCC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_v = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x794ULL)))))));
    if (((uint8_t)(((uint32_t)(v1_v)) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x28ULL))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)(((uint32_t)(v1_v)) + ((uint32_t)(((uint32_t)(((int32_t)0x404ULL)))))))))); return; }
  }
}
// Guest address 0x82A5D9B0
extern "C" void sub_82A5D9B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  double a2_farg1 = ctx.f2.f64;
  double a3_farg2 = ctx.f3.f64;
  double a4_farg3 = ctx.f4.f64;
  {
    uint32_t v5_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v5_obj) + 492u)), sw_stfs(a1_farg0));
    REX_STORE_U32(((uint32_t)((v5_obj) + 496u)), sw_stfs(a2_farg1));
    REX_STORE_U32(((uint32_t)((v5_obj) + 504u)), sw_stfs(a3_farg2));
    REX_STORE_U32(((uint32_t)((v5_obj) + 508u)), sw_stfs(a4_farg3));
  }
}
// Guest address 0x82A5E398
extern "C" void sub_82A5E398(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_vt = ((uint32_t)REX_LOAD_U32(a0_self));
    int32_t v2_idx = ({ uint32_t _c1 = a0_self; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_vt) + (uint32_t)(((int32_t)0xE8ULL)) * 4u)))); ctx.r3.u64 = a0_self__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82A5E3BCu; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; });
    { double _rv = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)((uint32_t)((int32_t)((((int32_t)((uint32_t)((int32_t)(v2_idx)) + (uint32_t)((int32_t)(((int32_t)0xDEULL)))))))) * (uint32_t)((int32_t)(((int32_t)0x4ULL))))))))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A5E3E0
extern "C" void sub_82A5E3E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x374ULL))))))); return; }
  }
}
// Guest address 0x82A5E7E8
extern "C" void sub_82A5E7E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 224u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x82A5EFE0
extern "C" void sub_82A5EFE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f1 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x19ULL)) * 4u)), sw_stfs(a1_f1));
  }
}
// Guest address 0x82A62CF0
extern "C" void sub_82A62CF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v0_temp_r3;
    uint32_t v1_temp_r3_2;
    if (((uint8_t)(((((uint8_t)(((uint32_t)(({ ctx.lr = 0x82A62D00u; sub_82595810(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }))) != ((uint32_t)(((uint32_t)0x0ULL))))))) && ((((uint8_t)(((uint32_t)(((v1_temp_r3_2 = (uint32_t)(({ ctx.lr = 0x82A62D0Cu; sub_822A15D0(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; })))))) != ((uint32_t)(((uint32_t)0x0ULL))))))))))
    {
      REX_STORE_U32((((uint32_t)(((uint32_t)(v1_temp_r3_2)) + ((uint32_t)(((uint32_t)(((int32_t)0xCDCULL)))))))), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)(0x820A07E0U))) + (uint32_t)(((int32_t)0x2CULL)))))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A62D38
extern "C" void sub_82A62D38(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    double v1_value = sw_lfs(REX_LOAD_U32(((uint32_t)(((a0_p)) + 220u))));
    uint32_t v2_ptr1 = ((uint32_t)REX_LOAD_U32(0x83989594U));
    uint32_t v3_ptr2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr1) + 80u))));
    uint32_t v4_ptr3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr2) + 60u))));
    uint32_t v5_ptr4 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr3) + 0u))));
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr4) + 1188u)))) - v1_value)); return; }
  }
}
// Guest address 0x82A62DF8
extern "C" void sub_82A62DF8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_rs(sw_lfd(REX_LOAD_U64(0x838DDE28U))); return; }
  }
}
// Guest address 0x82A64EA8
extern "C" void sub_82A64EA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ double _c1 = sw_rs(sw_lfd(REX_LOAD_U64(0x838DDE28U))); ctx.f1.f64 = _c1; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82A650E8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A650B8
extern "C" void sub_82A650B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_v = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1258ULL)))))));
    if (((uint8_t)((((uint8_t)(((uint32_t)(v1_v)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))) && (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x47CULL))))))))) < ((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)(((uint32_t)(v1_v)) + ((uint32_t)(((uint32_t)(((int32_t)0x4A0ULL))))))))))))))))))
    {
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    }
    (void)(({ double _c1 = sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u)))); ctx.f1.f64 = _c1; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82A650E8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A65500
extern "C" void sub_82A65500(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    { double _rv = sw_rs((({ ctx.lr = 0x82A65518u; sub_82661E58(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }) * sw_lfs(REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 1128u)))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A67BA0
extern "C" void sub_82A67BA0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_b = a1_arg1;
    uint32_t v3_lbl = 0x820A07E0U;
    double v4_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_b) + 8u))));
    if (((uint8_t)!sw_flt(v4_value, sw_lfs(REX_LOAD_U32(((uint32_t)((v3_lbl) + 40u)))))))
    {
      uint32_t v5_obj = a0_arg0;
      uint32_t v6_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v5_obj) + 212u))));
      if (((uint8_t)(((uint32_t)(v6_ptr)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      {
        uint32_t v7_sub = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_b) + 0u))));
        { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v6_ptr) + 1188u)))) - sw_lfs(REX_LOAD_U32(((uint32_t)((v7_sub) + 464u)))))); return; }
      }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_lbl) + 44u)))); return; }
  }
}
// Guest address 0x82A6CA98
extern "C" void sub_82A6CA98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    { double _rv = sw_rs((({ ctx.lr = 0x82A6CAB0u; sub_82661E58(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }) * sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 516u)))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A73308
extern "C" void sub_82A73308(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_obj = (uint32_t)ctx.r3.u64;
  const uint64_t a0_obj__raw = ctx.r3.u64;
  int32_t a1_a = (int32_t)ctx.r4.u64;
  int32_t a2_b = (int32_t)ctx.r5.u64;
  double a3_c = ctx.f1.f64;
  double a4_d = ctx.f2.f64;
  int32_t a5_e = (int32_t)ctx.r8.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 0u)), (uint32_t)(int32_t)(a1_a));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 4u)), (uint32_t)(int32_t)(a2_b));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 8u)), sw_stfs(a3_c));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 12u)), sw_stfs(a4_d));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 16u)), (uint32_t)(int32_t)(a5_e));
    uint32_t v6_vt = ((uint32_t)REX_LOAD_U32(a0_obj));
    (void)(({ uint32_t _c1 = a0_obj; uint64_t _c2 = ((uint64_t)REX_LOAD_U64(0x839B09A4U)); uint32_t _c3 = ((uint32_t)((a0_obj) + (uint32_t)(((int32_t)0x58ULL)))); uint32_t _c4 = ((uint32_t)(((uint32_t)(fp + 80)))); int32_t _c5 = ((int32_t)0x0ULL); uint32_t _f6 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v6_vt) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x104ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_obj__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.u64 = (uint64_t)_c3; ctx.r6.u64 = (uint64_t)_c4; ctx.r7.s64 = (int64_t)_c5; ctx.ctr.u64 = _f6; ctx.lr = 0x82A7334Cu; REX_CALL_INDIRECT_FUNC(_f6); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82A77998
extern "C" void sub_82A77998(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  double a2_arg2 = ctx.f1.f64;
  {
    uint32_t v3_self = a0_arg0;
    if (((uint8_t)(((uint32_t)(a1_arg1)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32(((uint32_t)((v3_self) + 368u)), sw_stfs(a2_arg2));
      (void)(({ uint32_t _t1 = (((uint32_t)((v3_self) + 372u))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)0x80000000ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
      { return; }
    }
    (void)(({ uint32_t _t4 = (((uint32_t)((v3_self) + 372u))); uint32_t _t5 = (uint32_t)REX_LOAD_U32(_t4); uint32_t _t6 = (uint32_t)((uint32_t)(((uint32_t)(_t5)) & ((uint32_t)(((uint32_t)(((int32_t)0x7FFFFFFFULL))))))); REX_STORE_U32(_t4, (uint32_t)_t6); _t6; }));
    REX_STORE_U32(((uint32_t)((v3_self) + 368u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0xBULL)) * 4u))))));
  }
}
// Guest address 0x82A77DE0
extern "C" void sub_82A77DE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x91ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82A7D5F8
extern "C" void sub_82A7D5F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v1_fp = (((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2A54ULL)))));
    double v2_f = sw_lfs(REX_LOAD_U32(v1_fp));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)), sw_stfs(v2_f));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u))))); return; }
  }
}
// Guest address 0x82A7D7B8
extern "C" void sub_82A7D7B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v1_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 12324u))))));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u))))); return; }
  }
}
// Guest address 0x82A7D810
extern "C" void sub_82A7D810(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v1_obj = a0_arg0;
    double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 12328u))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)), sw_stfs(v2_value));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u))))); return; }
  }
}
// Guest address 0x82A7D868
extern "C" void sub_82A7D868(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v1_obj = a0_arg0;
    double v2_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 12332u))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)), sw_stfs(v2_value));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u))))); return; }
  }
}
// Guest address 0x82A7DE88
extern "C" void sub_82A7DE88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  REX_STORE_U32((uint32_t)sp0 + 28u, ctx.r4.u32);  // address-taken param spilled to its home slot
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_pf = ((uint32_t)(((uint32_t)((v2_self) + 10624u))));
    REX_STORE_U32(v3_pf, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((uint32_t)(fp + 28))))))));
    uint32_t v4_pl = ((uint32_t)(((uint32_t)((v2_self) + 24u))));
    REX_STORE_U64(v4_pl, (uint64_t)(uint64_t)(((uint64_t)(((uint64_t)(((uint64_t)REX_LOAD_U64(v4_pl)))) | ((uint64_t)((sw_shlu64((uint64_t)(((uint64_t)0x1ULL)), (uint32_t)(((int32_t)0x2FULL))))))))));
  }
}
// Guest address 0x82A7DEB0
extern "C" void sub_82A7DEB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 10624u))))));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u))))); return; }
  }
}
// Guest address 0x82A7DEC0
extern "C" void sub_82A7DEC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  REX_STORE_U32((uint32_t)sp0 + 28u, ctx.r4.u32);  // address-taken param spilled to its home slot
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_pf = ((uint32_t)(((uint32_t)((v2_self) + 10620u))));
    REX_STORE_U32(v3_pf, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((uint32_t)(fp + 28))))))));
    uint32_t v4_pl = ((uint32_t)(((uint32_t)((v2_self) + 24u))));
    REX_STORE_U64(v4_pl, (uint64_t)(uint64_t)(((uint64_t)(((uint64_t)(((uint64_t)REX_LOAD_U64(v4_pl)))) | ((uint64_t)((sw_shlu64((uint64_t)(((uint64_t)0x1ULL)), (uint32_t)(((int32_t)0x30ULL))))))))));
  }
}
// Guest address 0x82A7DEE8
extern "C" void sub_82A7DEE8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 10620u))))));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u))))); return; }
  }
}
// Guest address 0x82A7E018
extern "C" void sub_82A7E018(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_bits = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  REX_STORE_U32((uint32_t)sp0 + 28u, ctx.r4.u32);  // address-taken param spilled to its home slot
  {
    double v2_f = sw_lfs(REX_LOAD_U32(((uint32_t)(((uint32_t)(fp + 28))))));
    REX_STORE_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x29CCULL))))), sw_stfs(v2_f));
    uint32_t v3_p = (((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x20ULL)))));
    REX_STORE_U64(v3_p, (uint64_t)(uint64_t)(((uint64_t)(((uint64_t)(((uint64_t)REX_LOAD_U64(v3_p)))) | ((uint64_t)((sw_shlu64((uint64_t)(((uint64_t)(((int32_t)0x1ULL)))), (uint32_t)(((int32_t)0x20ULL))))))))));
  }
}
// Guest address 0x82A7E048
extern "C" void sub_82A7E048(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  REX_STORE_U32((uint32_t)sp0 + 28u, ctx.r4.u32);  // address-taken param spilled to its home slot
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_pf = ((uint32_t)(((uint32_t)((v2_self) + 10692u))));
    REX_STORE_U32(v3_pf, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((uint32_t)(fp + 28))))))));
    uint32_t v4_pl = ((uint32_t)(((uint32_t)((v2_self) + 32u))));
    REX_STORE_U64(v4_pl, (uint64_t)(uint64_t)(((uint64_t)(((uint64_t)(((uint64_t)REX_LOAD_U64(v4_pl)))) | ((uint64_t)((sw_shlu64((uint64_t)(((uint64_t)0x1ULL)), (uint32_t)(((int32_t)0x22ULL))))))))));
  }
}
// Guest address 0x82A7E078
extern "C" void sub_82A7E078(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  REX_STORE_U32((uint32_t)sp0 + 28u, ctx.r4.u32);  // address-taken param spilled to its home slot
  {
    uint32_t v2_self = a0_arg0;
    double v3_value = sw_lfs(REX_LOAD_U32(((uint32_t)(((uint32_t)(fp + 28))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 10704u)), sw_stfs(v3_value));
    (void)(({ uint32_t _t1 = (((uint32_t)((v2_self) + 32u))); uint64_t _t2 = (uint64_t)REX_LOAD_U64(_t1); uint64_t _t3 = (uint64_t)((uint64_t)(((uint64_t)(_t2)) | ((uint64_t)(((uint64_t)0x80000000ULL))))); REX_STORE_U64(_t1, (uint64_t)_t3); _t3; }));
  }
}
// Guest address 0x82A7E0A0
extern "C" void sub_82A7E0A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  REX_STORE_U32((uint32_t)sp0 + 28u, ctx.r4.u32);  // address-taken param spilled to its home slot
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_pf = ((uint32_t)(((uint32_t)((v2_self) + 10696u))));
    REX_STORE_U32(v3_pf, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((uint32_t)(fp + 28))))))));
    uint32_t v4_pl = ((uint32_t)(((uint32_t)((v2_self) + 32u))));
    REX_STORE_U64(v4_pl, (uint64_t)(uint64_t)(((uint64_t)(((uint64_t)(((uint64_t)REX_LOAD_U64(v4_pl)))) | ((uint64_t)((sw_shlu64((uint64_t)(((uint64_t)0x1ULL)), (uint32_t)(((int32_t)0x21ULL))))))))));
  }
}
// Guest address 0x82A7ED70
extern "C" void sub_82A7ED70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_b_ = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_b = a1_b_;
    uint32_t v3_f = a1_b_;
    (void)(({ double _c1 = sw_rs((double)(int64_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v2_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))))); double _c2 = sw_rs((double)(int64_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v2_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))))); double _c3 = sw_rs((double)(int64_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v2_b) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))))); double _c4 = sw_rs((double)(int64_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v2_b) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))))); double _c5 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_f) + (uint32_t)(((int32_t)0x4ULL)) * 4u)))); double _c6 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_f) + (uint32_t)(((int32_t)0x5ULL)) * 4u)))); ctx.f1.f64 = _c1; ctx.f2.f64 = _c2; ctx.f3.f64 = _c3; ctx.f4.f64 = _c4; ctx.f5.f64 = _c5; ctx.f6.f64 = _c6; ctx.lr = 0x82A7EDDCu; sub_82A7C708(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82AB5C20
extern "C" void sub_82AB5C20(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 68u))))));
  }
}
// Guest address 0x82AB5FA8
extern "C" void sub_82AB5FA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  int32_t a1_a = (int32_t)ctx.r4.u64;
  const uint64_t a1_a__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    double v2_r = sw_rs(({ double _t1 = (sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xDULL)) * 4u))))); double _t2 = (sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xFULL)) * 4u))))); double _t3 = _t1 * _t2; _t1 != _t1 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t1) | 0x0008000000000000ull) : _t2 != _t2 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t2) | 0x0008000000000000ull) : _t3; }));
    int32_t v3_s;
    if (sw_fne(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xEULL)) * 4u)))), sw_lfs(REX_LOAD_U32(0x82000B34U))))
      (void)((v3_s = (int32_t)(((int32_t)0x1ULL))));
    else
      (void)((v3_s = (int32_t)((((sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xFULL)) * 4u)))), sw_lfs(REX_LOAD_U32(0x82000B34U))))) ? (int32_t)(((int32_t)0x0ULL)) : (int32_t)(((int32_t)0x1ULL))))));
    { int32_t _rv = ({ int32_t _c4 = a1_a; double _c5 = v2_r; int32_t _c6 = v3_s; ctx.r3.u64 = a1_a__raw; ctx.f1.f64 = _c5; ctx.r5.s64 = (int64_t)_c6; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82AAF8C8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82ADB4E0
extern "C" void sub_82ADB4E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  {
    uint32_t v4_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v4_self) + 0u)), (uint32_t)(int32_t)(a1_arg1));
    REX_STORE_U32(((uint32_t)((v4_self) + 4u)), (uint32_t)(int32_t)(a2_arg2));
    REX_STORE_U32(((uint32_t)((v4_self) + 8u)), (uint32_t)(int32_t)(a3_arg3));
    REX_STORE_U32(((uint32_t)((v4_self) + 12u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v4_self) + 20u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v4_self) + 16u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B48U))));
  }
}
// Guest address 0x82AF0B48
extern "C" void sub_82AF0B48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_self = a0_arg0;
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_self) + 116u)))))) == ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint32_t v4_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_self) + 260u))));
      (void)(({ uint32_t _c1 = v4_ptr; uint32_t _c2 = a2_arg2; int32_t _c3 = ((int32_t)0x4ULL); uint32_t _f4 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr) + 0u))))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = a2_arg2__raw; ctx.r5.s64 = (int64_t)_c3; ctx.ctr.u64 = _f4; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f4); ctx.fpscr.DisableFlushMode(); (void)0; }));
      { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
    }
    REX_STORE_U32(((uint32_t)((v3_self) + 124u)), sw_stfs(sw_lfs(REX_LOAD_U32(a2_arg2))));
    REX_STORE_U32(((uint32_t)((v3_self) + 120u)), (uint32_t)(int32_t)(((int32_t)0x1ULL)));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82B09C48
extern "C" void sub_82B09C48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.r3.u64 = (uint64_t)(uint32_t)(uint8_t)(((uint8_t)((((((uint8_t)(((sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))))) && ((sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))))))))) ? (int32_t)(((int32_t)0x1ULL)) : (int32_t)(((int32_t)0x0ULL)))))); return; }
  }
}
// Guest address 0x82B09C78
extern "C" void sub_82B09C78(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    int32_t v2_r;
    if (((uint8_t)((((uint8_t)((((uint8_t)((sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))))) && (sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))))))) && (sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))))))) && (sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))))))))
    {
      (void)((v2_r = (int32_t)(((int32_t)0x0ULL))));
    }
    else
    {
      (void)((v2_r = (int32_t)(((int32_t)0x1ULL))));
    }
    { ctx.r3.u64 = (uint64_t)(uint32_t)(uint8_t)(((uint8_t)(v2_r))); return; }
  }
}
// Guest address 0x82B18500
extern "C" void sub_82B18500(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint8_t v1_v = ((uint8_t)REX_LOAD_U8((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x11C8ULL)))))));
    { ctx.f1.f64 = sw_rs((sw_rs((double)(int64_t)(v1_v)) * sw_lfs(REX_LOAD_U32(0x82022BF4U)))); return; }
  }
}
// Guest address 0x82B18698
extern "C" void sub_82B18698(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_dst = (uint32_t)ctx.r3.u64;
  uint32_t a1_src = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x2CULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x2DULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x2EULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x2FULL)) * 4u))))));
  }
}
// Guest address 0x82B186C0
extern "C" void sub_82B186C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_ptr2 = a1_arg1;
    double v4_value = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 12u))));
    double v5_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 8u))));
    double v6_value3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 4u))));
    double v7_value4 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 0u))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 176u)), sw_stfs(v7_value4));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 180u)), sw_stfs(v6_value3));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 184u)), sw_stfs(v5_value2));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 188u)), sw_stfs(v4_value));
  }
}
// Guest address 0x82B1A080
extern "C" void sub_82B1A080(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82011FECU)); return; }
  }
}
// Guest address 0x82B1A090
extern "C" void sub_82B1A090(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x8200113CU)); return; }
  }
}
// Guest address 0x82B1A8A8
extern "C" void sub_82B1A8A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B48U)); return; }
  }
}
// Guest address 0x82B1A8D8
extern "C" void sub_82B1A8D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  {
    int32_t v1_v = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x28ULL)))))));
    if (((uint8_t)(((int32_t)(v1_v)) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      { ctx.f1.f64 = sw_rs(((((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)((((int32_t)((uint32_t)((int32_t)(v1_v)) + (uint32_t)((int32_t)(((int32_t)0x8ULL)))))))))))) * sw_lfd(REX_LOAD_U64(0x820221B8U))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B48U)); return; }
  }
}
// Guest address 0x82B1E0C0
extern "C" void sub_82B1E0C0(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_a = ctx.f1.f64;
  uint32_t a1_p = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    if (((uint8_t)(((uint32_t)(({ int32_t _c1 = ((int32_t)(a1_p)); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x82B1E0DCu; sub_82B35980(ctx, base); (uint32_t)ctx.r3.u64; }))) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32(a1_p, (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(a1_p)))) - (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82B3E720
extern "C" void sub_82B3E720(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_v = ((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL))))))))) - ((uint32_t)(((uint32_t)(((int32_t)0x1ULL)))))));
    uint32_t v2_base = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x14ULL)))))));
    uint32_t v3_i = ((uint32_t)(((uint32_t)((sw_shru32((uint32_t)(v1_v), (uint32_t)(((int32_t)0x2ULL)))))) & ((uint32_t)(((uint32_t)0x3FFFFFFCULL)))));
    uint32_t v4_j = sw_shlu32((uint32_t)((((uint32_t)(((uint32_t)(v1_v)) & ((uint32_t)(((uint32_t)0xFULL))))))), (uint32_t)(((int32_t)0x3ULL)));
    uint32_t v5_e = ((uint32_t)REX_LOAD_U32((((uint32_t)(((uint32_t)(v2_base)) + ((uint32_t)(v3_i)))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)(((uint32_t)(v5_e)) + ((uint32_t)(v4_j))))))); return; }
  }
}
// Guest address 0x82B3E740
extern "C" void sub_82B3E740(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_index = ((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 8u)))))) - ((uint32_t)(((uint32_t)(((int32_t)0x1ULL)))))));
    uint32_t v3_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 20u))));
    uint32_t v4_value = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + (uint32_t)(sw_shru32((uint32_t)(v2_index), (uint32_t)(((int32_t)0x4ULL)))) * 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((v4_value) + (uint32_t)(((uint32_t)(((uint32_t)(v2_index)) & ((uint32_t)(((uint32_t)(((int32_t)0xFULL)))))))) * 8u))) + 4u)))); return; }
  }
}
// Guest address 0x82B44460
extern "C" void sub_82B44460(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 28u))))) + 12u))))) + 32u))))) + 80u)))); return; }
  }
}
// Guest address 0x82B58698
extern "C" void sub_82B58698(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    uint8_t v2_value = ((uint8_t)REX_LOAD_U8(((uint32_t)((v1_self) + 52u))));
    uint8_t v3_masked = ((uint8_t)((((int32_t)(((int32_t)(((int32_t)(v2_value)))) & ((int32_t)(((int32_t)0x7ULL))))))));
    REX_STORE_U32(((uint32_t)((v1_self) + 44u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v1_self) + 40u)), (uint32_t)(int32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))));
    double v4_value_f = sw_lfs(REX_LOAD_U32(0x82000B48U));
    REX_STORE_U32(((uint32_t)((v1_self) + 28u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v1_self) + 36u)), sw_stfs(v4_value_f));
    REX_STORE_U32(((uint32_t)((v1_self) + 24u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v1_self) + 32u)), sw_stfs(v4_value_f));
    REX_STORE_U8(((uint32_t)((v1_self) + 52u)), (uint8_t)(uint8_t)(v3_masked));
    REX_STORE_U32(((uint32_t)((v1_self) + 48u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
  }
}
// Guest address 0x82B586D8
extern "C" void sub_82B586D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_idx = (uint32_t)ctx.r4.u64;
  uint32_t a2_src = (uint32_t)ctx.r5.u64;
  {
    if (((uint8_t)(((uint32_t)(a1_idx)) < ((uint32_t)(((uint32_t)(((int32_t)0x4ULL))))))))
    {
      (void)(({ uint32_t _t1 = ((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xFC8ULL)))))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)(sw_shls32((int32_t)(((int32_t)0x1ULL)), (uint32_t)(a1_idx)))))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
      REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)((sw_shlu32((uint32_t)((((uint32_t)(((uint32_t)(a1_idx)) + ((uint32_t)(((uint32_t)(((int32_t)0x1F5ULL))))))))), (uint32_t)(((int32_t)0x3ULL)))))))), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_src) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
      REX_STORE_U32((((uint32_t)((((uint32_t)((a0_p) + (uint32_t)((sw_shlu32((uint32_t)(a1_idx), (uint32_t)(((int32_t)0x3ULL)))))))) + (uint32_t)(((int32_t)0xFACULL))))), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_src) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    }
  }
}
// Guest address 0x82B59778
extern "C" void sub_82B59778(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_q = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x34ULL)))))));
    if (((uint8_t)(((uint32_t)(v1_q)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(v1_q)); return; }
    }
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(0x82000B00U)); return; }
  }
}
// Guest address 0x82B59798
extern "C" void sub_82B59798(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_o = ((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_p)) + 52u))));
    if (((uint8_t)(((uint32_t)(v1_o)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(((uint32_t)(((v1_o)) + 8u)))); return; }
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(0x82000B00U)); return; }
  }
}
// Guest address 0x82B62738
extern "C" void sub_82B62738(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(0x820285C8U)); return; }
  }
}
// Guest address 0x82B62748
extern "C" void sub_82B62748(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(0x820285D0U)); return; }
  }
}
// Guest address 0x82B62758
extern "C" void sub_82B62758(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(0x820285F0U)); return; }
  }
}
// Guest address 0x82B62768
extern "C" void sub_82B62768(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(0x820285D8U)); return; }
  }
}
// Guest address 0x82B62778
extern "C" void sub_82B62778(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(0x820285E0U)); return; }
  }
}
// Guest address 0x82B92508
extern "C" void sub_82B92508(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B34U)); return; }
  }
}
// Guest address 0x82B92568
extern "C" void sub_82B92568(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_mid = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 16u))));
    uint32_t v3_leaf = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_mid) + 32u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_leaf) + 80u)))); return; }
  }
}
// Guest address 0x82B925E8
extern "C" void sub_82B925E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_out = (uint32_t)ctx.r3.u64;
  {
    double v1_a = sw_lfs(REX_LOAD_U32(0x82000B48U));
    double v2_b = sw_lfs(REX_LOAD_U32(0x82000B34U));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v1_a));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v1_a));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v2_b));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(v2_b));
  }
}
// Guest address 0x82B98FC8
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82B98FC8(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82B98FC8(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint8_t a2_arg2 = (uint8_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 128u;  // original frame: stwu r1,-128(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 128u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v3_obj = a0_arg0;
    uint32_t v4_local2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 16u))));
    (void)(({ uint32_t _c1 = ((uint32_t)(fp + 80)); int32_t _c2 = ((int32_t)(((uint32_t)(((uint32_t)((v4_local2) + 8u)))))); uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v4_local2) + 8u))))) + (uint32_t)(((int32_t)0x5ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.ctr.u64 = _f3; ctx.lr = 0x82B98FFCu; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
    uint8_t v5_value = (((uint8_t)((((uint8_t)((((uint8_t)((((uint8_t)!sw_fgt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))))) && (((uint8_t)!sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))))))))) && (((uint8_t)!sw_fgt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))))))))) && (((uint8_t)!sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))))))));
    if (((uint8_t)((v5_value) != 0)))
    {
      if (((uint8_t)((a2_arg2) != 0)))
      {
        int32_t v6_local1 = ((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 20u))));
        { int32_t _rv = ({ int32_t _c4 = v6_local1; int32_t _c5 = ((int32_t)(((uint32_t)(0x838E9E70U)))); double _c6 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))); double _c7 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))); ctx.r3.s64 = (int64_t)_c4; ctx.r4.s64 = (int64_t)_c5; ctx.f1.f64 = _c6; ctx.f2.f64 = _c7; ctx.lr = 0x82B99068u; sub_82B63DB0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
        { int32_t _rv = ((int32_t)0x1ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
      }
      else
      {
        { int32_t _rv = ((int32_t)0x1ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
      }
    }
    { int32_t _rv = ((int32_t)0x0ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BA1E98
extern "C" void sub_82BA1E98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 44u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 48u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 12u))))));
  }
}
// Guest address 0x82BA22F8
extern "C" void sub_82BA22F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_x = ctx.f1.f64;
  double a2_y = ctx.f2.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(a1_x));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(a2_y));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B48U))));
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x38ULL)))); uint32_t _c2 = ((uint32_t)(fp + 80)); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82BA2324u; sub_82BACCD0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BA6790
extern "C" void sub_82BA6790(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 12u))))));
  }
}
// Guest address 0x82BA67A8
extern "C" void sub_82BA67A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    double v2_x;
    double v3_y;
    int32_t v4_result;
    (void)((v2_x = (sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))))));
    (void)((v3_y = (sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))))));
    if (sw_feq(v2_x, v3_y))
    {
      (void)((v2_x = (sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))))));
      (void)((v3_y = (sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))))));
      if (sw_feq(v2_x, v3_y))
      {
        (void)((v2_x = (sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))))));
        (void)((v3_y = (sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))))));
      }
    }
    (void)((v4_result = (int32_t)(((int32_t)0x1ULL))));
    if (((uint8_t)!((sw_flt(v2_x, v3_y)))))
    {
      (void)((v4_result = (int32_t)(((int32_t)0x0ULL))));
    }
    { ctx.r3.u64 = (uint64_t)(uint32_t)(uint8_t)(((uint8_t)(v4_result))); return; }
  }
}
// Guest address 0x82BA67E8
extern "C" void sub_82BA67E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr0 = a0_arg0;
    uint32_t v3_ptr1 = a1_arg1;
    uint32_t v4_value0 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr0) + 0u))));
    uint32_t v5_value1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr1) + 0u))));
    if (((uint8_t)(((uint32_t)(v4_value0)) != ((uint32_t)(v5_value1)))))
    {
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)(((uint8_t)(((uint32_t)(v4_value0)) < ((uint32_t)(v5_value1))))))); return; }
    }
    int32_t v6_result = ((int32_t)0x1ULL);
    if (((uint8_t)!((sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr0) + 8u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr1) + 8u)))))))))
    {
      (void)((v6_result = (int32_t)(((int32_t)0x0ULL))));
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)(((uint8_t)(v6_result))))); return; }
  }
}
// Guest address 0x82BA6D78
extern "C" void sub_82BA6D78(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_table = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 56u))));
    uint32_t v3_n = ((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 44u)))))) - ((uint32_t)(((uint32_t)(((int32_t)0x1ULL)))))));
    uint32_t v4_idx = ((uint32_t)(((uint32_t)((sw_shru32((uint32_t)(v3_n), (uint32_t)(((int32_t)0x2ULL)))))) & ((uint32_t)(((uint32_t)0xFFFFFFFCULL)))));
    uint32_t v5_off = ((uint32_t)(((uint32_t)((sw_shlu32((uint32_t)(v3_n), (uint32_t)(((int32_t)0x3ULL)))))) & ((uint32_t)(((uint32_t)0x78ULL)))));
    uint32_t v6_entry = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((v2_table) + 0u))) + (uint32_t)(sw_shru32((uint32_t)(v4_idx), (uint32_t)(((int32_t)0x2ULL)))) * 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((v6_entry) + (uint32_t)(v5_off)))))); return; }
  }
}
// Guest address 0x82BA6D98
extern "C" void sub_82BA6D98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_n = ((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2CULL))))))))) - ((uint32_t)(((uint32_t)(((int32_t)0x1ULL)))))));
    uint32_t v2_base = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x38ULL)))))));
    uint32_t v3_e = ((uint32_t)REX_LOAD_U32((((uint32_t)((v2_base) + (uint32_t)((((uint32_t)(((uint32_t)((sw_shru32((uint32_t)(v1_n), (uint32_t)(((int32_t)0x2ULL)))))) & ((uint32_t)(((uint32_t)0xFFFFFFFCULL))))))))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)((v3_e) + (uint32_t)((sw_shlu32((uint32_t)((((uint32_t)(((uint32_t)(v1_n)) & ((uint32_t)(((uint32_t)(((int32_t)0xFULL))))))))), (uint32_t)(((int32_t)0x3ULL)))))))) + (uint32_t)(((int32_t)0x4ULL))))))); return; }
  }
}
// Guest address 0x82BAAEA0
extern "C" void sub_82BAAEA0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    uint8_t v2_r = ((uint8_t)(((int32_t)0x1ULL)));
    if (sw_feq(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))))
    {
      if (((uint8_t)!((sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))))))))
      {
        (void)((v2_r = (uint8_t)(((uint8_t)(((int32_t)0x0ULL))))));
      }
    }
    else
    {
      if (((uint8_t)!((sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))))))))
      {
        (void)((v2_r = (uint8_t)(((uint8_t)(((int32_t)0x0ULL))))));
      }
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)(v2_r))); return; }
  }
}
// Guest address 0x82BAD700
extern "C" void sub_82BAD700(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_value = ctx.f1.f64;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_obj) + 492u)), sw_stfs(a1_value));
    REX_STORE_U8(((uint32_t)((v2_obj) + 496u)), (uint8_t)(uint8_t)(sw_fgt(a1_value, sw_rs(0x0.0p+0))));
  }
}
// Guest address 0x82BAD798
extern "C" void sub_82BAD798(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    int32_t v2_r = ((int32_t)0x1ULL);
    if (((uint8_t)!((sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))))))))
    {
      (void)((v2_r = (int32_t)(((int32_t)0x0ULL))));
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)(((uint8_t)(v2_r))))); return; }
  }
}
// Guest address 0x82BADF30
extern "C" void sub_82BADF30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_n = ((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x44ULL))))))))) - ((uint32_t)(((uint32_t)(((int32_t)0x1ULL)))))));
    uint32_t v2_base = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x50ULL)))))));
    uint32_t v3_a = ((uint32_t)(((uint32_t)((sw_shru32((uint32_t)(v1_n), (uint32_t)(((int32_t)0x2ULL)))))) & ((uint32_t)(((uint32_t)0x3FFFFFFCULL)))));
    uint32_t v4_b = ((uint32_t)(((uint32_t)(v1_n)) & ((uint32_t)(((uint32_t)0xFULL)))));
    uint32_t v5_e = ((uint32_t)REX_LOAD_U32((((uint32_t)(((uint32_t)(v2_base)) + ((uint32_t)(v3_a)))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)(((uint32_t)(v5_e)) + ((uint32_t)((sw_shlu32((uint32_t)(v4_b), (uint32_t)(((int32_t)0x3ULL))))))))))); return; }
  }
}
// Guest address 0x82BADF50
extern "C" void sub_82BADF50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_a;
    uint32_t v2_table = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 80u))));
    uint32_t v3_n = ((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 68u)))))) - ((uint32_t)(((uint32_t)(((int32_t)0x1ULL)))))));
    uint32_t v4_idx = ((uint32_t)(((uint32_t)((sw_shru32((uint32_t)(v3_n), (uint32_t)(((int32_t)0x2ULL)))))) & ((uint32_t)(((uint32_t)0xFFFFFFFCULL)))));
    uint32_t v5_entry = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((v2_table) + 0u))) + (uint32_t)(sw_shru32((uint32_t)(v4_idx), (uint32_t)(((int32_t)0x2ULL)))) * 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)((v5_entry) + (uint32_t)((sw_shlu32((uint32_t)((((uint32_t)(((uint32_t)(v3_n)) & ((uint32_t)(((uint32_t)(((int32_t)0xFULL))))))))), (uint32_t)(((int32_t)0x3ULL)))))))) + (uint32_t)(((int32_t)0x4ULL))))))); return; }
  }
}
// Guest address 0x82BDA2A8
extern "C" void sub_82BDA2A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_dst = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    (void)(({ int32_t _c1 = a0_a; uint32_t _c2 = ((uint32_t)(fp + 80)); ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82BDA2C4u; sub_82BD9F78(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32(((uint32_t)((a1_dst) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a1_dst) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BDB558
extern "C" void sub_82BDB558(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    int32_t v1_r;
    double v2_t = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x18ULL)))))));
    if (sw_fgt(v2_t, sw_lfs(REX_LOAD_U32(0x82005230U))))
    {
      (void)((v1_r = (int32_t)(((int32_t)0x1ULL))));
    }
    else
    {
      (void)((v1_r = (int32_t)(((int32_t)0x0ULL))));
      if (sw_fgt(sw_lfs(REX_LOAD_U32((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1CULL))))))), sw_lfs(REX_LOAD_U32(0x82005230U))))
      {
        (void)((v1_r = (int32_t)(((int32_t)0x1ULL))));
      }
    }
    { ctx.r3.u64 = (uint64_t)(uint32_t)(uint8_t)(((uint8_t)(v1_r))); return; }
  }
}
// Guest address 0x82BE1C20
extern "C" void sub_82BE1C20(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    { double _rv = sw_rs((({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x80ULL))))))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x82BE1C34u; sub_82C0B348(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }) * sw_lfs(REX_LOAD_U32(0x82005218U)))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BE1C50
extern "C" void sub_82BE1C50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    { double _rv = sw_rs((({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x80ULL))))))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x82BE1C64u; sub_82C0B3D0(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }) * sw_lfs(REX_LOAD_U32(0x82005218U)))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BE28F0
extern "C" void sub_82BE28F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 144u)), (uint32_t)(int32_t)(((int32_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 144u)))))) | ((int32_t)(((int32_t)0x2000ULL)))))));
    (void)(({ ctx.lr = 0x82BE291Cu; sub_82B5ACF8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ ctx.lr = 0x82BE2920u; sub_82BEDAA0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ uint32_t _c1 = a0_arg0; double _c2 = a1_arg1; ctx.r3.u64 = a0_arg0__raw; ctx.f1.f64 = _c2; ctx.lr = 0x82BE292Cu; sub_82B5B958(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BE2948
extern "C" void sub_82BE2948(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _t1 = (((uint32_t)((((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0x90ULL))))))))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)(((int32_t)0x2000ULL))))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
    (void)(({ ctx.lr = 0x82BE2974u; sub_82B5ACF8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ ctx.lr = 0x82BE2978u; sub_82BEDAA0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c4 = a0_arg0; double _c5 = a1_farg0; ctx.r3.u64 = a0_arg0__raw; ctx.f1.f64 = _c5; ctx.lr = 0x82BE2984u; sub_82B5BBA0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BE29A0
extern "C" void sub_82BE29A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _t1 = ((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x90ULL)))))); uint32_t _t2 = (uint32_t)REX_LOAD_U32(_t1); uint32_t _t3 = (uint32_t)((uint32_t)(((uint32_t)(_t2)) | ((uint32_t)(((uint32_t)0x2000ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
    (void)(({ ctx.lr = 0x82BE29CCu; sub_82B5ACF8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ ctx.lr = 0x82BE29D0u; sub_82BEDAA0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ uint32_t _c4 = a0_a; double _c5 = a1_f; ctx.r3.u64 = a0_a__raw; ctx.f1.f64 = _c5; ctx.lr = 0x82BE29DCu; sub_82B5BDE8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BF6770
extern "C" void sub_82BF6770(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_dst = (uint32_t)ctx.r3.u64;
  uint32_t a1_src = (uint32_t)ctx.r4.u64;
  {
    double v2_value0 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + 40u))));
    double v3_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + 44u))));
    double v4_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + 48u))));
    double v5_value3 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + 52u))));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v2_value0));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v3_value1));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v4_value2));
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(v5_value3));
  }
}
// Guest address 0x82BFD3C8
extern "C" void sub_82BFD3C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_obj = a0_self;
    double v2_val90 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 144u))));
    double v3_val98 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 152u))));
    if (sw_feq(v3_val98, v2_val90))
    {
      double v4_val9c = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 156u))));
      double v5_val94 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 148u))));
      if (sw_feq(v4_val9c, v5_val94))
      {
        { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
      }
    }
    (void)(({ uint32_t _c1 = a0_self; double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 144u)))); double _c3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 148u)))); ctx.r3.u64 = a0_self__raw; ctx.f1.f64 = _c2; ctx.f2.f64 = _c3; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82BFD2B0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BFDB70
extern "C" void sub_82BFDB70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_ptr = a0_arg0;
    (void)(({ uint32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)0x0ULL); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.lr = 0x82BFDB94u; sub_82BFDAC0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 24u)), sw_stfs(a1_farg0));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82BFDBB0
extern "C" void sub_82BFDBB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_ptr = a0_arg0;
    (void)(({ uint32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)0x1ULL); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.lr = 0x82BFDBD4u; sub_82BFDAC0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 28u)), sw_stfs(a1_farg0));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82C06468
extern "C" void sub_82C06468(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82C06480u; sub_82BED2D8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U16((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x24ULL))))), (uint16_t)(int16_t)(((int16_t)(((int32_t)0x0ULL)))));
    double v1_f = sw_lfs(REX_LOAD_U32(0x8200521CU));
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1CULL))))), sw_stfs(v1_f));
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x20ULL))))), sw_stfs(v1_f));
    { uint32_t _rv = a0_p; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.u64 = (uint64_t)(uint32_t)(uint32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82C0BC78
extern "C" void sub_82C0BC78(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    int32_t v2_r;
    if (((uint8_t)((((uint8_t)((((uint8_t)!((sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))))))) && (((uint8_t)!((sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))))))))))) && (((uint8_t)!((sw_fgt(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))))))))))
    {
      (void)((v2_r = (int32_t)(((int32_t)0x1ULL))));
      if (sw_fgt(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))))
        (void)((v2_r = (int32_t)(((int32_t)0x0ULL))));
    }
    else
    {
      (void)((v2_r = (int32_t)(((int32_t)0x0ULL))));
    }
    { ctx.r3.u64 = (uint64_t)(uint32_t)(uint8_t)(((uint8_t)(v2_r))); return; }
  }
}
// Guest address 0x82C1A438
extern "C" void sub_82C1A438(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint8_t v2_result;
    if (((uint8_t)((((uint8_t)((((uint8_t)((sw_flt(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 16u)))), sw_lfd(REX_LOAD_U64(((uint32_t)((a1_arg1) + 16u)))))) || (sw_flt(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 24u)))), sw_lfd(REX_LOAD_U64(((uint32_t)((a1_arg1) + 24u))))))))) || (sw_fgt(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 0u)))), sw_lfd(REX_LOAD_U64(((uint32_t)((a1_arg1) + 0u))))))))) || (sw_fgt(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 8u)))), sw_lfd(REX_LOAD_U64(((uint32_t)((a1_arg1) + 8u)))))))))
    {
      (void)((v2_result = (uint8_t)(((uint8_t)(((int32_t)0x0ULL))))));
    }
    else
    {
      (void)((v2_result = (uint8_t)(((uint8_t)(((int32_t)0x1ULL))))));
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)(v2_result))); return; }
  }
}
// Guest address 0x82C1EF38
extern "C" void sub_82C1EF38(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_src = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_src) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_src) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B48U))));
    (void)(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _c3 = ((uint32_t)(fp + 80)); ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.r5.u64 = (uint64_t)_c3; ctx.lr = 0x82C1EF70u; sub_82B5EFF8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    { uint32_t _rv = a0_a; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.u64 = (uint64_t)(uint32_t)(uint32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82C1F260
extern "C" void sub_82C1F260(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_ptr = ({ ctx.lr = 0x82C1F278u; sub_82C1ADE0(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    if (((uint8_t)((((uint8_t)((((uint8_t)(((uint32_t)(v1_ptr)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))) && (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_ptr) + 8u)))))) >= ((int32_t)(((int32_t)0x0ULL))))))))) && (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_ptr) + 8u)))))) <= ((int32_t)(((int32_t)0x5ULL)))))))))
    {
      (void)(({ double _c1 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_ptr) + 56u)))); double _c2 = a0_arg0; ctx.f1.f64 = _c1; ctx.f2.f64 = _c2; ctx.lr = 0x82C1F2A0u; sub_82BDB688(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82C1F2B8
extern "C" void sub_82C1F2B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_p = ({ ctx.lr = 0x82C1F2D0u; sub_82C1ADE0(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    if (((uint8_t)(((uint32_t)(v1_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      int32_t v2_v = ((int32_t)REX_LOAD_U32((((uint32_t)((v1_p) + (uint32_t)(((int32_t)0x8ULL)))))));
      if (((uint8_t)((((uint8_t)(((int32_t)(v2_v)) >= ((int32_t)(((int32_t)0x0ULL)))))) && (((uint8_t)(((int32_t)(v2_v)) <= ((int32_t)(((int32_t)0x5ULL)))))))))
      {
        (void)(({ double _c1 = a0_f; double _c2 = sw_lfs(REX_LOAD_U32((((uint32_t)((v1_p) + (uint32_t)(((int32_t)0x34ULL))))))); ctx.f1.f64 = _c1; ctx.f2.f64 = _c2; ctx.lr = 0x82C1F2F8u; sub_82BDB688(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      }
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82C2B7E8
extern "C" void sub_82C2B7E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_ptr = a0_arg0;
    if (((uint8_t)(((int32_t)(((int32_t)(((uint8_t)REX_LOAD_U8(((uint32_t)((v2_ptr) + 0u)))))))) >= ((int32_t)(((int32_t)0x5ULL))))))
    {
      (void)(({ ctx.lr = 0x82C2B814u; sub_82C2AD10(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
    REX_STORE_U64(((uint32_t)((v2_ptr) + 8u)), sw_stfd(a1_arg1));
    REX_STORE_U8(((uint32_t)((v2_ptr) + 0u)), (uint8_t)(uint8_t)(((uint8_t)(((int32_t)0x3ULL)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82C2FF00
extern "C" void sub_82C2FF00(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_ptr74 = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 24u))));
    uint32_t v2_ptr10 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_ptr74) + 116u))));
    uint32_t v3_node = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr10) + 16u))));
    uint32_t v4_n = ({ uint32_t _c1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_node) + 8u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.lr = 0x82C2FF2Cu; sub_82C1CBE8(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    uint32_t v5_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    double v6_value = (((double)(int64_t)(v4_n)) * sw_lfd(REX_LOAD_U64(0x8202EA10U)));
    if (((uint8_t)(((int32_t)(((int32_t)(((uint8_t)REX_LOAD_U8(((uint32_t)((v5_obj) + 0u)))))))) >= ((int32_t)(((int32_t)0x5ULL))))))
    {
      (void)(({ uint32_t _c2 = v5_obj; ctx.r3.u64 = (uint64_t)_c2; ctx.lr = 0x82C2FF60u; sub_82C2AD10(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
    REX_STORE_U64(((uint32_t)((v5_obj) + 8u)), sw_stfd(v6_value));
    REX_STORE_U8(((uint32_t)((v5_obj) + 0u)), (uint8_t)(uint8_t)(((uint8_t)(((int32_t)0x3ULL)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82C36250
extern "C" void sub_82C36250(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_dst = a0_arg0;
    uint32_t v3_src = a1_arg1;
    REX_STORE_U64(((uint32_t)((v2_dst) + 8u)), sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((v3_src) + 56u))))));
    REX_STORE_U8(((uint32_t)((v2_dst) + 0u)), (uint8_t)(int8_t)(((int8_t)(((int32_t)0x3ULL)))));
  }
}
// Guest address 0x82C5BAF0
extern "C" void sub_82C5BAF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x38ULL))))), sw_stfd(({ int32_t _c1 = a2_arg2; ctx.r3.u64 = a2_arg2__raw; ctx.lr = 0x82C5BB0Cu; sub_82C47748(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CC9FC0
extern "C" void sub_82CC9FC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 80u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
}
// Guest address 0x82CC9FD8
extern "C" void sub_82CC9FD8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 88u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
}
// Guest address 0x82CCA0F8
extern "C" void sub_82CCA0F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_b, sw_stfd(((double)(int64_t)((((uint32_t)(((int32_t)REX_LOAD_U32(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0x30ULL)))))))))))))));
  }
}
// Guest address 0x82CCA110
extern "C" void sub_82CCA110(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 48u)), (uint32_t)(uint32_t)(((uint32_t)sw_fctidz(a1_farg0))));
  }
}
// Guest address 0x82CCA120
extern "C" void sub_82CCA120(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd(((double)(int64_t)(((int64_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 52u))))))))));
  }
}
// Guest address 0x82CCA138
extern "C" void sub_82CCA138(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x34ULL))))), (uint32_t)(uint32_t)(((uint32_t)sw_fctidz(a1_f))));
  }
}
// Guest address 0x82CCA158
extern "C" void sub_82CCA158(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 72u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
}
// Guest address 0x82CCA170
extern "C" void sub_82CCA170(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 144u))))));
  }
}
// Guest address 0x82CCA180
extern "C" void sub_82CCA180(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(((uint32_t)((v2_self) + 144u)), sw_stfd(a1_arg1));
  }
}
// Guest address 0x82CCA188
extern "C" void sub_82CCA188(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((v2_self) + 128u))))));
  }
}
// Guest address 0x82CCA198
extern "C" void sub_82CCA198(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(((uint32_t)((v2_self) + 128u)), sw_stfd(a1_arg1));
  }
}
// Guest address 0x82CCA1A0
extern "C" void sub_82CCA1A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((v2_self) + 136u))))));
  }
}
// Guest address 0x82CCA1B0
extern "C" void sub_82CCA1B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(((uint32_t)((v2_self) + 136u)), sw_stfd(a1_arg1));
  }
}
// Guest address 0x82CCA228
extern "C" void sub_82CCA228(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 112u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
}
// Guest address 0x82CCA240
extern "C" void sub_82CCA240(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 120u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
}
// Guest address 0x82CCA2B0
extern "C" void sub_82CCA2B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((v2_ptr) + 112u))))));
  }
}
// Guest address 0x82CCA2C0
extern "C" void sub_82CCA2C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_d = ctx.f1.f64;
  {
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x70ULL))))), sw_stfd(a1_d));
  }
}
// Guest address 0x82CCA2D8
extern "C" void sub_82CCA2D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 96u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
}
// Guest address 0x82CCA2F0
extern "C" void sub_82CCA2F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 104u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
}
// Guest address 0x82CD1940
extern "C" void sub_82CD1940(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD1960u; sub_82CD0B88(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x40ULL))))))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1990
extern "C" void sub_82CD1990(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_x = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD19B0u; sub_82CD0B88(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x40ULL))))), sw_stfd((a1_x * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD19D8
extern "C" void sub_82CD19D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD19F8u; sub_82CD0B88(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x48ULL))))))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1A28
extern "C" void sub_82CD1A28(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD1A48u; sub_82CD0B88(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x48ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1A70
extern "C" void sub_82CD1A70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_o = (uint32_t)ctx.r3.u64;
  const uint64_t a0_o__raw = ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t a1_out__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_o; uint32_t _c2 = a1_out; ctx.r3.u64 = a0_o__raw; ctx.r4.u64 = a1_out__raw; ctx.lr = 0x82CD1A90u; sub_82CD0CC0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((a0_o) + 56u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1AC0
extern "C" void sub_82CD1AC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD1AE0u; sub_82CD0CC0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x38ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1B08
extern "C" void sub_82CD1B08(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t a0_p__raw = ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_p; ctx.r3.u64 = a0_p__raw; ctx.lr = 0x82CD1B28u; sub_82CD0CC0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x40ULL))))))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1B58
extern "C" void sub_82CD1B58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD1B78u; sub_82CD0CC0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x40ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1BA0
extern "C" void sub_82CD1BA0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD1BC0u; sub_82CD0DF8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x70ULL))))))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1BF0
extern "C" void sub_82CD1BF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t a0_p__raw = ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_p; ctx.r3.u64 = a0_p__raw; ctx.lr = 0x82CD1C10u; sub_82CD0DF8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x70ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1C38
extern "C" void sub_82CD1C38(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t a0_p__raw = ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_p; ctx.r3.u64 = a0_p__raw; ctx.lr = 0x82CD1C58u; sub_82CD0DF8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x78ULL))))))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1C88
extern "C" void sub_82CD1C88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x82CD1CA8u; sub_82CD0DF8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x78ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1CD0
extern "C" void sub_82CD1CD0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD1CF0u; sub_82CD0FF0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x60ULL))))))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1D20
extern "C" void sub_82CD1D20(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD1D40u; sub_82CD0FF0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x60ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1D68
extern "C" void sub_82CD1D68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD1D88u; sub_82CD0FF0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x68ULL))))))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD1DB8
extern "C" void sub_82CD1DB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x82CD1DD8u; sub_82CD0FF0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x68ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD2030
extern "C" void sub_82CD2030(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x82CD2050u; sub_82CD1130(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)(((a0_arg0)) + 64u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD2080
extern "C" void sub_82CD2080(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD20A0u; sub_82CD1130(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x40ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD20C8
extern "C" void sub_82CD20C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD20E8u; sub_82CD1130(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)(((a0_arg0)) + 72u)))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD2118
extern "C" void sub_82CD2118(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD2138u; sub_82CD1130(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x48ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD2160
extern "C" void sub_82CD2160(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD2180u; sub_82CD1130(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x50ULL))))))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD21B0
extern "C" void sub_82CD21B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD21D0u; sub_82CD1130(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x50ULL))))), sw_stfd((a1_f * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD21F8
extern "C" void sub_82CD21F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x82CD2218u; sub_82CD1130(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U64(a1_out, sw_stfd((sw_lfd(REX_LOAD_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x58ULL))))))) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CD2248
extern "C" void sub_82CD2248(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82CD2268u; sub_82CD1130(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    REX_STORE_U64((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x58ULL))))), sw_stfd((a1_arg1 * sw_lfd(REX_LOAD_U64(0x82028138U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CE2F48
extern "C" void sub_82CE2F48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_out, sw_stfd(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL))))))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x82CE2F64u; sub_82BE1C50(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CE2F80
extern "C" void sub_82CE2F80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_out, sw_stfd(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2CULL))))))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x82CE2F9Cu; sub_82BE1C20(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF2F58
extern "C" void sub_82CF2F58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    double v2_v = ({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL))))))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x82CF2F74u; sub_82B5A5D8(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U64(a1_out, sw_stfd((v2_v * sw_lfd(REX_LOAD_U64(0x82028298U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF2F98
extern "C" void sub_82CF2F98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_obj = a0_arg0;
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 44u)))); double _c2 = (a1_arg1 * sw_lfd(REX_LOAD_U64(0x82011E90U))); ctx.r3.s64 = (int64_t)_c1; ctx.f1.f64 = _c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82B5C038(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF36F8
extern "C" void sub_82CF36F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0x2CULL))))))));
    uint32_t v3_vt = ((uint32_t)REX_LOAD_U32((v2_o)));
    REX_STORE_U64((a1_b), sw_stfd(({ uint32_t _c1 = v2_o; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_vt) + (uint32_t)(((int32_t)0x2CULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF3720u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3868
extern "C" void sub_82CF3868(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL)))))));
    uint32_t v3_vt = ((uint32_t)REX_LOAD_U32(v2_o));
    REX_STORE_U64(a1_out, sw_stfd(({ uint32_t _c1 = v2_o; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_vt) + (uint32_t)(((int32_t)0x2DULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF3890u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF38A8
extern "C" void sub_82CF38A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2CULL)))))));
    REX_STORE_U64(a1_out, sw_stfd(({ uint32_t _c1 = v2_o; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_o))) + (uint32_t)(((int32_t)0x2EULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF38D0u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3C20
extern "C" void sub_82CF3C20(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_obj = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_obj) + (uint32_t)(((int32_t)0x2CULL)))))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_o))) + (uint32_t)(((int32_t)0x1EULL)) * 4u))));
    REX_STORE_U64(a1_out, sw_stfd(({ uint32_t _c1 = v2_o; uint32_t _f2 = v3_f; ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF3C48u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3C78
extern "C" void sub_82CF3C78(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x2CULL)))))));
    uint32_t v3_vt = ((uint32_t)REX_LOAD_U32(v2_o));
    REX_STORE_U64(a1_out, sw_stfd(({ uint32_t _c1 = v2_o; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_vt) + (uint32_t)(((int32_t)0x20ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF3CA0u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3CD0
extern "C" void sub_82CF3CD0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL)))))));
    double v3_v = ({ uint32_t _c1 = v2_obj; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_obj))) + (uint32_t)(((int32_t)0x22ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF3CF8u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U64(a1_out, sw_stfd(v3_v));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3E70
extern "C" void sub_82CF3E70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_a)) + 44u))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)(((v2_obj)) + 0u))))) + (uint32_t)(((int32_t)0x18ULL)) * 4u))));
    REX_STORE_U64(a1_out, sw_stfd((({ uint32_t _c1 = v2_obj; uint32_t _f2 = v3_f; ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF3E98u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }) * sw_lfd(REX_LOAD_U64(0x82028298U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3EC0
extern "C" void sub_82CF3EC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL)))))));
    uint32_t v3_vt = ((uint32_t)REX_LOAD_U32(v2_o));
    (void)(({ uint32_t _c1 = v2_o; double _c2 = (a1_f * sw_lfd(REX_LOAD_U64(0x82011E90U))); uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_vt) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x5CULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3EE0
extern "C" void sub_82CF3EE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL)))))));
    double v3_v = ({ uint32_t _c1 = v2_o; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_o))) + (uint32_t)(((int32_t)0x1AULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF3F08u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U64(a1_out, sw_stfd((v3_v * sw_lfd(REX_LOAD_U64(0x82028298U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3F30
extern "C" void sub_82CF3F30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x2CULL)))))));
    uint32_t v3_vt = ((uint32_t)REX_LOAD_U32(v2_o));
    (void)(({ uint32_t _c1 = v2_o; double _c2 = (a1_f * sw_lfd(REX_LOAD_U64(0x82011E90U))); uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_vt) + (uint32_t)(((int32_t)0x19ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3F50
extern "C" void sub_82CF3F50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x2CULL)))))));
    double v3_v = ({ uint32_t _c1 = v2_o; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_o))) + (uint32_t)(((int32_t)0x1CULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF3F78u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U64(a1_out, sw_stfd((v3_v * sw_lfd(REX_LOAD_U64(0x82028298U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF3FA0
extern "C" void sub_82CF3FA0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2CULL)))))));
    double v3_d = (a1_f * sw_lfd(REX_LOAD_U64(0x82011E90U)));
    (void)(({ uint32_t _c1 = v2_o; double _c2 = v3_d; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_o))) + (uint32_t)(((int32_t)0x1BULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF4128
extern "C" void sub_82CF4128(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 44u))));
    uint32_t v4_fn = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 0u))))) + (uint32_t)(((int32_t)0x2AULL)) * 4u))));
    REX_STORE_U64(a1_out, sw_stfd(({ uint32_t _c1 = v3_obj; uint32_t _f2 = v4_fn; ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF4150u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF4180
extern "C" void sub_82CF4180(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 44u))));
    uint32_t v4_fn = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 0u))))) + (uint32_t)(((int32_t)0x12ULL)) * 4u))));
    REX_STORE_U64(a1_out, sw_stfd(({ uint32_t _c1 = v3_obj; uint32_t _f2 = v4_fn; ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF41A8u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF41D8
extern "C" void sub_82CF41D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_self)) + 44u))));
    uint32_t v3_o = v2_obj;
    double v4_result = ({ uint32_t _c1 = v2_obj; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_o) + 0u))))) + (uint32_t)(((int32_t)0x14ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF4200u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U64(a1_out, sw_stfd(v4_result));
    { double _rv = v4_result; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF4230
extern "C" void sub_82CF4230(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2CULL)))))));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_o))) + (uint32_t)(((int32_t)0x16ULL)) * 4u))));
    REX_STORE_U64(a1_out, sw_stfd((({ uint32_t _c1 = v2_o; uint32_t _f2 = v3_f; ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.lr = 0x82CF4258u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }) * sw_lfd(REX_LOAD_U64(0x82011EB0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF4280
extern "C" void sub_82CF4280(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2CULL)))))));
    uint32_t v3_vt = ((uint32_t)REX_LOAD_U32(v2_o));
    (void)(({ uint32_t _c1 = v2_o; double _c2 = (a1_f * sw_lfd(REX_LOAD_U64(0x82028138U))); uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_vt) + (uint32_t)(((int32_t)0x15ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82CF6390
extern "C" void sub_82CF6390(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_a = ctx.f1.f64;
  double a2_b = ctx.f2.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    double v3_d = sw_lfd(REX_LOAD_U64(0x82028138U));
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1CULL))))))); double _c2 = sw_rs(((a1_a * v3_d))); double _c3 = sw_rs(((a2_b * v3_d))); ctx.r3.s64 = (int64_t)_c1; ctx.f1.f64 = _c2; ctx.f2.f64 = _c3; ctx.lr = 0x82CF63C4u; sub_82B66578(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ int32_t _c4 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x20ULL))))))); ctx.r3.s64 = (int64_t)_c4; ctx.lr = 0x82CF63CCu; sub_82B59810(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E160
extern "C" void sub_82D0E160(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_p = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_p, sw_stfd(({ ctx.lr = 0x82D0E178u; sub_82DD66E0(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E190
extern "C" void sub_82D0E190(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_arg1, sw_stfd(({ ctx.lr = 0x82D0E1A8u; sub_82DD6618(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E1C0
extern "C" void sub_82D0E1C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_arg1, sw_stfd(({ ctx.lr = 0x82D0E1D8u; sub_82DD7750(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E3F8
extern "C" void sub_82D0E3F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_p = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_p, sw_stfd(({ ctx.lr = 0x82D0E410u; sub_82DD6A48(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E428
extern "C" void sub_82D0E428(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_p = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_p, sw_stfd(({ ctx.lr = 0x82D0E440u; sub_82DD6968(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E458
extern "C" void sub_82D0E458(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_arg1, sw_stfd(({ ctx.lr = 0x82D0E470u; sub_82DD67A8(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E488
extern "C" void sub_82D0E488(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_p = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_p, sw_stfd(({ ctx.lr = 0x82D0E4A0u; sub_82DD6AA8(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E4B8
extern "C" void sub_82D0E4B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_arg1, sw_stfd(({ ctx.lr = 0x82D0E4D0u; sub_82DD5FF8(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E560
extern "C" void sub_82D0E560(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_p = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_p, sw_stfd(({ ctx.lr = 0x82D0E578u; sub_82DD6888(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E590
extern "C" void sub_82D0E590(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_x = ctx.f1.f64;
  uint32_t a1_p = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_p, sw_stfd(sw_fsqrt(a0_x)));
  }
}
// Guest address 0x82D0E5A0
extern "C" void sub_82D0E5A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_a = (int32_t)ctx.r3.u64;
  uint32_t a1_p = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_p, sw_stfd(({ ctx.lr = 0x82D0E5B8u; sub_82DD7F70(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D0E990
extern "C" void sub_82D0E990(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_d = ctx.f1.f64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U64(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)), sw_stfd(a0_d));
    uint64_t v2_mask = sw_shlu64((uint64_t)(((uint64_t)0x7FFULL)), (uint32_t)(((int32_t)0x34ULL)));
    uint64_t v3_ref = sw_shlu64((uint64_t)(((uint64_t)0x7FFULL)), (uint32_t)(((int32_t)0x34ULL)));
    uint8_t v4_ok = (((uint8_t)(((uint64_t)((((uint64_t)(((uint64_t)(((uint64_t)REX_LOAD_U64(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)))))) & ((uint64_t)(v2_mask))))))) == ((uint64_t)(v3_ref)))));
    REX_STORE_U8(a1_out, (uint8_t)(uint8_t)((((uint8_t)(((int32_t)(((int32_t)(v4_ok)))) == ((int32_t)(((int32_t)0x0ULL))))))));
  }
}
// Guest address 0x82D13000
extern "C" void sub_82D13000(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    double v2_v = ({ ctx.lr = 0x82D13020u; sub_82D0D718(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x20ULL))))), sw_stfd(v2_v));
    REX_STORE_U64(a1_b, sw_stfd(v2_v));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D13900
extern "C" void sub_82D13900(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)0x0ULL); double _c3 = a1_farg0; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D0DBF0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D13918
extern "C" void sub_82D13918(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_value = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)0x1ULL); double _c3 = a1_value; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D0DBF0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D13930
extern "C" void sub_82D13930(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)0x2ULL); double _c3 = a1_farg0; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D0DBF0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D13948
extern "C" void sub_82D13948(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)0x3ULL); double _c3 = a1_farg0; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D0DBF0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D13958
extern "C" void sub_82D13958(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    double v2_v = ({ ctx.lr = 0x82D13978u; sub_82D0D718(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; });
    REX_STORE_U64((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x20ULL))))), sw_stfd(v2_v));
    REX_STORE_U64((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x8ULL))))), sw_stfd(v2_v));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D146A0
extern "C" void sub_82D146A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ int32_t _c1 = a2_arg2; int32_t _c2 = a3_arg3; double _c3 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a2_arg2__raw; ctx.r4.u64 = a3_arg3__raw; ctx.f1.f64 = _c3; ctx.lr = 0x82D146C8u; sub_82D0D7C0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c4 = a1_arg1; ctx.r3.u64 = a1_arg1__raw; ctx.lr = 0x82D146D0u; sub_82CBCE70(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A4E8
extern "C" void sub_82D1A4E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_b = (int32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  int32_t a2_c = (int32_t)ctx.r5.u64;
  const uint64_t a2_c__raw = ctx.r5.u64;
  int32_t a3_d = (int32_t)ctx.r6.u64;
  const uint64_t a3_d__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    { double _rv = ({ double _c1 = ((double)(int64_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x28ULL))))))))); int32_t _c2 = a1_b; int32_t _c3 = a2_c; int32_t _c4 = a3_d; int32_t _c5 = ((int32_t)0x0ULL); ctx.f1.f64 = _c1; ctx.r4.u64 = a1_b__raw; ctx.r5.u64 = a2_c__raw; ctx.r6.u64 = a3_d__raw; ctx.r7.s64 = (int64_t)_c5; ctx.lr = 0x82D1A510u; sub_82D13E28(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A520
extern "C" void sub_82D1A520(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ int32_t _c1 = ((int32_t)(a0_arg0)); int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; int32_t _c4 = a3_arg3; int32_t _c5 = ((int32_t)0x1ULL); double _c6 = ((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 40u)))))); ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.r6.u64 = a3_arg3__raw; ctx.r7.s64 = (int64_t)_c5; ctx.f1.f64 = _c6; ctx.lr = 0x82D1A548u; sub_82D13E28(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A558
extern "C" void sub_82D1A558(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v4_value = ((int32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 40u))));
    (void)(({ double _c1 = ((double)(int64_t)(((int64_t)(v4_value)))); int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; int32_t _c4 = a3_arg3; int32_t _c5 = ((int32_t)0x2ULL); ctx.f1.f64 = _c1; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.r6.u64 = a3_arg3__raw; ctx.r7.s64 = (int64_t)_c5; ctx.lr = 0x82D1A580u; sub_82D13E28(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A590
extern "C" void sub_82D1A590(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_b = (int32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  int32_t a2_c = (int32_t)ctx.r5.u64;
  const uint64_t a2_c__raw = ctx.r5.u64;
  int32_t a3_d = (int32_t)ctx.r6.u64;
  const uint64_t a3_d__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    { double _rv = ({ double _c1 = ((double)(int64_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x28ULL))))))))); int32_t _c2 = a1_b; int32_t _c3 = a2_c; int32_t _c4 = a3_d; int32_t _c5 = ((int32_t)0x0ULL); ctx.f1.f64 = _c1; ctx.r4.u64 = a1_b__raw; ctx.r5.u64 = a2_c__raw; ctx.r6.u64 = a3_d__raw; ctx.r7.s64 = (int64_t)_c5; ctx.lr = 0x82D1A5B8u; sub_82D13D20(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A5C8
extern "C" void sub_82D1A5C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ int32_t _c1 = ((int32_t)(a0_arg0)); int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; int32_t _c4 = a3_arg3; int32_t _c5 = ((int32_t)0x1ULL); double _c6 = ((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 40u)))))); ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.r6.u64 = a3_arg3__raw; ctx.r7.s64 = (int64_t)_c5; ctx.f1.f64 = _c6; ctx.lr = 0x82D1A5F0u; sub_82D13D20(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A600
extern "C" void sub_82D1A600(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v4_value = ((int32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 40u))));
    (void)(({ double _c1 = ((double)(int64_t)(((int64_t)(v4_value)))); int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; int32_t _c4 = a3_arg3; int32_t _c5 = ((int32_t)0x2ULL); ctx.f1.f64 = _c1; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.r6.u64 = a3_arg3__raw; ctx.r7.s64 = (int64_t)_c5; ctx.lr = 0x82D1A628u; sub_82D13D20(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A638
extern "C" void sub_82D1A638(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ double _c1 = ((double)(int64_t)(((int32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 40u)))))); int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; int32_t _c4 = a3_arg3; int32_t _c5 = ((int32_t)0x3ULL); ctx.f1.f64 = _c1; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.r6.u64 = a3_arg3__raw; ctx.r7.s64 = (int64_t)_c5; ctx.lr = 0x82D1A660u; sub_82D13D20(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A670
extern "C" void sub_82D1A670(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); int32_t _c5 = ((int32_t)0x0ULL); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.f1.f64 = _c4; ctx.r7.s64 = (int64_t)_c5; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13E28(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A680
extern "C" void sub_82D1A680(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); int32_t _c5 = ((int32_t)0x1ULL); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.f1.f64 = _c4; ctx.r7.s64 = (int64_t)_c5; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13E28(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A690
extern "C" void sub_82D1A690(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); int32_t _c5 = ((int32_t)0x2ULL); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.f1.f64 = _c4; ctx.r7.s64 = (int64_t)_c5; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13E28(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A6A0
extern "C" void sub_82D1A6A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; int32_t _c4 = a3_arg3; int32_t _c5 = ((int32_t)0x0ULL); double _c6 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.r6.u64 = a3_arg3__raw; ctx.r7.s64 = (int64_t)_c5; ctx.f1.f64 = _c6; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13D20(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A6B0
extern "C" void sub_82D1A6B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; int32_t _c4 = a3_arg3; int32_t _c5 = ((int32_t)0x1ULL); double _c6 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.r6.u64 = a3_arg3__raw; ctx.r7.s64 = (int64_t)_c5; ctx.f1.f64 = _c6; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13D20(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A6C0
extern "C" void sub_82D1A6C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; int32_t _c4 = a3_arg3; int32_t _c5 = ((int32_t)0x2ULL); double _c6 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.r6.u64 = a3_arg3__raw; ctx.r7.s64 = (int64_t)_c5; ctx.f1.f64 = _c6; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13D20(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A6D0
extern "C" void sub_82D1A6D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = a1_arg1; int32_t _c3 = a2_arg2; int32_t _c4 = a3_arg3; int32_t _c5 = ((int32_t)0x3ULL); double _c6 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = a1_arg1__raw; ctx.r5.u64 = a2_arg2__raw; ctx.r6.u64 = a3_arg3__raw; ctx.r7.s64 = (int64_t)_c5; ctx.f1.f64 = _c6; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13D20(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A7A8
extern "C" void sub_82D1A7A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)0x0ULL); double _c3 = a1_farg0; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13F08(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A7C0
extern "C" void sub_82D1A7C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)0x1ULL); double _c3 = a1_farg0; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13F08(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D1A7D8
extern "C" void sub_82D1A7D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)0x2ULL); double _c3 = a1_farg0; double _c4 = sw_lfd(REX_LOAD_U64(0x82000B00U)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.f2.f64 = _c4; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82D13F08(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D35B18
extern "C" void sub_82D35B18(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_d = ctx.f1.f64;
  {
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x38ULL))))), sw_stfd(a1_d));
  }
}
// Guest address 0x82D35B20
extern "C" void sub_82D35B20(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((v2_obj) + 64u))))));
  }
}
// Guest address 0x82D35B30
extern "C" void sub_82D35B30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U64(((uint32_t)((v2_obj) + 64u)), sw_stfd(a1_farg0));
  }
}
// Guest address 0x82D35E10
extern "C" void sub_82D35E10(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 16u))));
    uint32_t v3_p = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 60u))));
    uint32_t v4_q = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_p) + 344u))));
    uint32_t v5_r = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_q) + 8u))));
    (void)(({ uint32_t _c1 = v5_r; double _c2 = sw_rs(a1_arg1); uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v5_r) + 0u))))) + (uint32_t)(((int32_t)0x20ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D3DE70
extern "C" void sub_82D3DE70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  {
    double v2_a = sw_lfd(REX_LOAD_U64(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x5ULL)) * 8u))));
    double v3_b = sw_lfd(REX_LOAD_U64(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x4ULL)) * 8u))));
    double v4_c = sw_lfd(REX_LOAD_U64(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x6ULL)) * 8u))));
    REX_STORE_U64(a1_out, sw_stfd((std::fma(v4_c, v4_c, (((std::fma(v3_b, v3_b, ((v2_a * v2_a))))))))));
  }
}
// Guest address 0x82D3DE90
extern "C" void sub_82D3DE90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U64(((uint32_t)((v2_obj) + 32u)), sw_stfd(a1_farg0));
  }
}
// Guest address 0x82D3DE98
extern "C" void sub_82D3DE98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((v2_obj) + 32u))))));
  }
}
// Guest address 0x82D3DEA8
extern "C" void sub_82D3DEA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_d = ctx.f1.f64;
  {
    REX_STORE_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x28ULL))))), sw_stfd(a1_d));
  }
}
// Guest address 0x82D3DEB0
extern "C" void sub_82D3DEB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((v2_self) + 40u))))));
  }
}
// Guest address 0x82D3DEC0
extern "C" void sub_82D3DEC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(((uint32_t)((v2_self) + 48u)), sw_stfd(a1_arg1));
  }
}
// Guest address 0x82D3DEC8
extern "C" void sub_82D3DEC8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((v2_self) + 56u))))));
  }
}
// Guest address 0x82D3DED8
extern "C" void sub_82D3DED8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  {
    REX_STORE_U64(((uint32_t)((a0_self) + 32u)), sw_stfd((-(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_self) + 32u))))))));
    REX_STORE_U64(((uint32_t)((a0_self) + 40u)), sw_stfd((-(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_self) + 40u))))))));
    REX_STORE_U64(((uint32_t)((a0_self) + 48u)), sw_stfd((-(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_self) + 48u))))))));
  }
}
// Guest address 0x82D3DF00
extern "C" void sub_82D3DF00(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = a0_arg0;
    double v3_value28 = sw_lfd(REX_LOAD_U64(((uint32_t)((v2_obj) + 40u))));
    double v4_value20 = sw_lfd(REX_LOAD_U64(((uint32_t)((v2_obj) + 32u))));
    double v5_value30 = sw_lfd(REX_LOAD_U64(((uint32_t)((v2_obj) + 48u))));
    double v6_sum_sq = (std::fma(v4_value20, v4_value20, ((v3_value28 * v3_value28))));
    (void)((v6_sum_sq = ((std::fma(v5_value30, v5_value30, (v6_sum_sq))))));
    REX_STORE_U64(a1_arg1, sw_stfd(sw_fsqrt(v6_sum_sq)));
    double v7_value20b = sw_lfd(REX_LOAD_U64(((uint32_t)((v2_obj) + 32u))));
    REX_STORE_U64(((uint32_t)((v2_obj) + 32u)), sw_stfd((v7_value20b / sw_lfd(REX_LOAD_U64(a1_arg1)))));
    double v8_value28b = sw_lfd(REX_LOAD_U64(((uint32_t)((v2_obj) + 40u))));
    REX_STORE_U64(((uint32_t)((v2_obj) + 40u)), sw_stfd((v8_value28b / sw_lfd(REX_LOAD_U64(a1_arg1)))));
    double v9_value30b = sw_lfd(REX_LOAD_U64(((uint32_t)((v2_obj) + 48u))));
    REX_STORE_U64(((uint32_t)((v2_obj) + 48u)), sw_stfd((v9_value30b / sw_lfd(REX_LOAD_U64(a1_arg1)))));
  }
}
// Guest address 0x82D3DF50
extern "C" void sub_82D3DF50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_v = (uint32_t)ctx.r3.u64;
  {
    double v1_inv = ((0x1.0000000000000p+0) / sw_lfd(REX_LOAD_U64(((uint32_t)((a0_v) + 56u)))));
    REX_STORE_U64(((uint32_t)((a0_v) + 32u)), sw_stfd((v1_inv * sw_lfd(REX_LOAD_U64(((uint32_t)((a0_v) + 32u)))))));
    REX_STORE_U64(((uint32_t)((a0_v) + 40u)), sw_stfd((v1_inv * sw_lfd(REX_LOAD_U64(((uint32_t)((a0_v) + 40u)))))));
    REX_STORE_U64(((uint32_t)((a0_v) + 48u)), sw_stfd((v1_inv * sw_lfd(REX_LOAD_U64(((uint32_t)((a0_v) + 48u)))))));
  }
}
// Guest address 0x82D3DF88
extern "C" void sub_82D3DF88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    REX_STORE_U64(((uint32_t)((a0_self) + 32u)), sw_stfd(({ double _t1 = (a1_arg1); double _t2 = (sw_lfd(REX_LOAD_U64(((uint32_t)((a0_self) + 32u))))); double _t3 = _t1 * _t2; _t2 != _t2 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t2) | 0x0008000000000000ull) : _t1 != _t1 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t1) | 0x0008000000000000ull) : _t3; })));
    REX_STORE_U64(((uint32_t)((a0_self) + 40u)), sw_stfd(({ double _t4 = (a1_arg1); double _t5 = (sw_lfd(REX_LOAD_U64(((uint32_t)((a0_self) + 40u))))); double _t6 = _t4 * _t5; _t4 != _t4 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t4) | 0x0008000000000000ull) : _t5 != _t5 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t5) | 0x0008000000000000ull) : _t6; })));
    REX_STORE_U64(((uint32_t)((a0_self) + 48u)), sw_stfd(({ double _t7 = (a1_arg1); double _t8 = (sw_lfd(REX_LOAD_U64(((uint32_t)((a0_self) + 48u))))); double _t9 = _t7 * _t8; _t7 != _t7 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t7) | 0x0008000000000000ull) : _t8 != _t8 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t8) | 0x0008000000000000ull) : _t9; })));
  }
}
// Guest address 0x82D3E420
extern "C" void sub_82D3E420(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((v2_self) + 56u)))) + sw_lfd(REX_LOAD_U64(((uint32_t)((v2_self) + 32u)))))));
  }
}
// Guest address 0x82D3E438
extern "C" void sub_82D3E438(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U64(a1_arg1, sw_stfd((sw_lfd(REX_LOAD_U64(((uint32_t)((v2_self) + 48u)))) + sw_lfd(REX_LOAD_U64(((uint32_t)((v2_self) + 40u)))))));
  }
}
// Guest address 0x82D3E498
extern "C" void sub_82D3E498(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  {
    uint8_t v2_v;
    if (((uint8_t)((sw_fgt(sw_lfd(REX_LOAD_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x28ULL))))))), sw_lfd(REX_LOAD_U64(0x82000B00U)))) && (sw_fgt(sw_lfd(REX_LOAD_U64((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x20ULL))))))), sw_lfd(REX_LOAD_U64(0x82000B00U)))))))
    {
      (void)((v2_v = (uint8_t)(((uint8_t)(((int32_t)0x0ULL))))));
    }
    else
    {
      (void)((v2_v = (uint8_t)(((uint8_t)(((int32_t)0x1ULL))))));
    }
    REX_STORE_U8(a1_out, (uint8_t)(uint8_t)(v2_v));
  }
}
// Guest address 0x82D422F8
extern "C" void sub_82D422F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  uint32_t a2_p = (uint32_t)ctx.r5.u64;
  uint32_t a3_q = (uint32_t)ctx.r6.u64;
  {
    uint32_t v4_pa = a2_p;
    uint32_t v5_qa = a3_q;
    double v6_x = (sw_lfd(REX_LOAD_U64(((uint32_t)((v4_pa) + 40u)))) - sw_lfd(REX_LOAD_U64(((uint32_t)((v5_qa) + 40u)))));
    double v7_y = (sw_lfd(REX_LOAD_U64(((uint32_t)((v4_pa) + 32u)))) - sw_lfd(REX_LOAD_U64(((uint32_t)((v5_qa) + 32u)))));
    REX_STORE_U64(a1_out, sw_stfd(sw_fsqrt((std::fma(v7_y, v7_y, ((v6_x * v6_x)))))));
  }
}
// Guest address 0x82D433F8
extern "C" void sub_82D433F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_s = (uint32_t)ctx.r3.u64;
  int32_t a1_x = (int32_t)ctx.r4.u64;
  const uint64_t a1_x__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    int32_t v2_r;
    if (((uint8_t)((((uint8_t)!sw_fgt(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_s) + 40u)))), sw_lfd(REX_LOAD_U64(0x82000B00U))))) || (((uint8_t)!sw_fgt(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_s) + 32u)))), sw_lfd(REX_LOAD_U64(0x82000B00U))))))))
    {
      (void)((v2_r = (int32_t)(((int32_t)0x1ULL))));
    }
    else
    {
      (void)((v2_r = (int32_t)(((int32_t)0x0ULL))));
    }
    (void)(({ int32_t _c1 = a1_x; int32_t _c2 = v2_r; ctx.r3.u64 = a1_x__raw; ctx.r4.s64 = (int64_t)_c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82CBCD00(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D44470
extern "C" void sub_82D44470(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U64(a1_arg1, sw_stfd(({ int32_t _c1 = ((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0x20ULL))))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x82D4448Cu; sub_82D43FD8(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D44788
extern "C" void sub_82D44788(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_out = (uint32_t)ctx.r3.u64;
  uint32_t a1_in = (uint32_t)ctx.r4.u64;
  {
    double v2_t = sw_lfd(REX_LOAD_U64(((uint32_t)((a1_in) + (uint32_t)(((int32_t)0x4ULL)) * 8u))));
    double v3_u = sw_lfd(REX_LOAD_U64(((uint32_t)((a1_in) + (uint32_t)(((int32_t)0x5ULL)) * 8u))));
    double v4_v = sw_lfd(REX_LOAD_U64(((uint32_t)((a1_in) + (uint32_t)(((int32_t)0x6ULL)) * 8u))));
    double v5_w = sw_lfd(REX_LOAD_U64(((uint32_t)((a1_in) + (uint32_t)(((int32_t)0x7ULL)) * 8u))));
    double v6_x = sw_lfd(REX_LOAD_U64(((uint32_t)((a1_in) + (uint32_t)(((int32_t)0x8ULL)) * 8u))));
    double v7_y = sw_lfd(REX_LOAD_U64(((uint32_t)((a1_in) + (uint32_t)(((int32_t)0x9ULL)) * 8u))));
    double v8_z = sw_lfd(REX_LOAD_U64(0x82000B00U));
    REX_STORE_U64(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x2ULL)) * 8u)), sw_stfd(v8_z));
    REX_STORE_U64(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x6ULL)) * 8u)), sw_stfd(v8_z));
    REX_STORE_U64(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x0ULL)) * 8u)), sw_stfd(v2_t));
    REX_STORE_U64(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x4ULL)) * 8u)), sw_stfd(v3_u));
    REX_STORE_U64(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x1ULL)) * 8u)), sw_stfd(v4_v));
    REX_STORE_U64(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x5ULL)) * 8u)), sw_stfd(v5_w));
    REX_STORE_U64(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x3ULL)) * 8u)), sw_stfd(v6_x));
    REX_STORE_U64(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x7ULL)) * 8u)), sw_stfd(v7_y));
  }
}
// Guest address 0x82D4DB40
extern "C" void sub_82D4DB40(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(((int32_t)0x12ULL)) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82D4DB64u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    REX_STORE_U64(a1_out, sw_stfd((sw_lfs(REX_LOAD_U32((((uint32_t)((v2_o) + (uint32_t)(((int32_t)0x38ULL))))))) * sw_lfd(REX_LOAD_U64(0x8202B1E0U)))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D4DB90
extern "C" void sub_82D4DB90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ({ uint32_t _c1 = a0_arg0; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_arg0))) + (uint32_t)(((int32_t)0x12ULL)) * 4u)))); ctx.r3.u64 = a0_arg0__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82D4DBB4u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    REX_STORE_U64(a1_out, sw_stfd(sw_rs((sw_lfs(REX_LOAD_U32((((uint32_t)((v2_o) + (uint32_t)(((int32_t)0x18ULL))))))) * sw_lfs(REX_LOAD_U32(0x82005218U))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D4DBE0
extern "C" void sub_82D4DBE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_p = ({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(a0_a))) + (uint32_t)(((int32_t)0x12ULL)) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82D4DC04u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    REX_STORE_U64(a1_out, sw_stfd(sw_rs((sw_lfs(REX_LOAD_U32((((uint32_t)((v2_p) + (uint32_t)(((int32_t)0x1CULL))))))) * sw_lfs(REX_LOAD_U32(0x82005218U))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D4DC30
extern "C" void sub_82D4DC30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_vt = ((uint32_t)REX_LOAD_U32(a0_a));
    uint32_t v3_r = ({ uint32_t _c1 = a0_a; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_vt) + (uint32_t)(((int32_t)0x12ULL)) * 4u)))); ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82D4DC54u; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    double v4_d = (sw_rs((sw_lfs(REX_LOAD_U32((((uint32_t)((v3_r) + (uint32_t)(((int32_t)0x34ULL))))))) * sw_lfs(REX_LOAD_U32(0x82005218U)))));
    REX_STORE_U64(a1_b, sw_stfd(v4_d));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D4DEE8
extern "C" void sub_82D4DEE8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_o = ((uint32_t)REX_LOAD_U32(a0_a));
    uint32_t v3_f = ((uint32_t)REX_LOAD_U32((((uint32_t)((v2_o) + (uint32_t)(((int32_t)0x48ULL)))))));
    uint32_t v4_r = ({ uint32_t _c1 = a0_a; uint32_t _f2 = v3_f; ctx.r3.u64 = a0_a__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82D4DF0Cu; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    REX_STORE_U64(a1_out, sw_stfd(sw_lfs(REX_LOAD_U32((((uint32_t)((v4_r) + (uint32_t)(((int32_t)0x28ULL)))))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D4DF28
extern "C" void sub_82D4DF28(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  double a1_x = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_vt = ((uint32_t)REX_LOAD_U32(a0_self));
    uint32_t v3_o = ({ uint32_t _c1 = a0_self; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_vt) + (uint32_t)(((int32_t)0x12ULL)) * 4u)))); ctx.r3.u64 = a0_self__raw; ctx.ctr.u64 = _f2; ctx.lr = 0x82D4DF4Cu; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    REX_STORE_U32((((uint32_t)((v3_o) + (uint32_t)(((int32_t)0x28ULL))))), sw_stfs(sw_rs(a1_x)));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82D4E838
extern "C" void sub_82D4E838(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  {
    uint8_t v2_v = ((uint8_t)REX_LOAD_U8((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1CULL)))))))) + (uint32_t)(((int32_t)0x2CULL)))))));
    REX_STORE_U64(a1_out, sw_stfd((((double)(int64_t)(v2_v)) * sw_lfd(REX_LOAD_U64(0x820475F0U)))));
  }
}
// Guest address 0x82D4E860
extern "C" void sub_82D4E860(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 28u))));
    REX_STORE_U64(a1_arg1, sw_stfd(((sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 56u)))) * sw_lfd(REX_LOAD_U64(0x8202B1E0U))))));
  }
}
// Guest address 0x82D4E880
extern "C" void sub_82D4E880(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 28u))));
    REX_STORE_U64(a1_arg1, sw_stfd((sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 28u)))) * sw_lfs(REX_LOAD_U32(0x82005218U)))))));
  }
}
// Guest address 0x82D4E8D0
extern "C" void sub_82D4E8D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 28u))));
    REX_STORE_U64(a1_arg1, sw_stfd((sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 52u)))) * sw_lfs(REX_LOAD_U32(0x82005218U)))))));
  }
}
// Guest address 0x82D4E9B0
extern "C" void sub_82D4E9B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 28u))));
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 40u))))));
  }
}
// Guest address 0x82D4E9C0
extern "C" void sub_82D4E9C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32(((((uint32_t)(((a0_a)) + (uint32_t)(((int32_t)0x1CULL))))))));
    REX_STORE_U32(((((uint32_t)(((v2_p)) + (uint32_t)(((int32_t)0x28ULL)))))), sw_stfs(sw_rs(a1_f)));
  }
}
// Guest address 0x82D4E9F8
extern "C" void sub_82D4E9F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 28u))));
    REX_STORE_U64(a1_arg1, sw_stfd((sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 24u)))) * sw_lfs(REX_LOAD_U32(0x82005218U)))))));
  }
}
// Guest address 0x82D58D48
extern "C" void sub_82D58D48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U64(a1_arg1, sw_stfd(sw_lfd(REX_LOAD_U64(((uint32_t)((a0_arg0) + 48u))))));
  }
}
// Guest address 0x82DBF6A0
extern "C" void sub_82DBF6A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_b = (int32_t)ctx.r4.u64;
  uint32_t a2_c = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U64(((uint32_t)((((uint32_t)(fp + 80))) + 0u)), sw_stfd(sw_lfd(REX_LOAD_U64(a2_c))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 8u)), (uint32_t)(int32_t)(a1_b));
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x4ULL))))))); uint32_t _c2 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82DBF6C4u; sub_82DBBD18(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82DBF6D8
extern "C" void sub_82DBF6D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 128u;  // original frame: stwu r1,-128(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 128u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U64(((uint32_t)((((uint32_t)(fp + 96))) + 0u)), sw_stfd(((double)(int64_t)(((uint32_t)REX_LOAD_U32(a2_arg2))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 96))) + 8u)), (uint32_t)(int32_t)(a1_arg1));
    (void)(({ uint32_t _c1 = ((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 4u)))); uint32_t _c2 = ((uint32_t)(((uint32_t)(fp + 96)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82DBF708u; sub_82DBBD18(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82DBF718
extern "C" void sub_82DBF718(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_b = (int32_t)ctx.r4.u64;
  uint32_t a2_c = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 128u;  // original frame: stwu r1,-128(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 128u;  // r1 inside the body; frame objects live at fp+off
  {
    double v3_d;
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + 96))) + 0u))) + 8u)), (uint32_t)(int32_t)(a1_b));
    REX_STORE_U64(((uint32_t)((((uint32_t)(fp + 96))) + 0u)), sw_stfd(((double)(int64_t)(((int32_t)REX_LOAD_U32(a2_c))))));
    (void)(({ uint32_t _c1 = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x4ULL))))))); uint32_t _c2 = ((uint32_t)(((uint32_t)(fp + 96)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82DBF74Cu; sub_82DBBD18(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82DC3458
extern "C" void sub_82DC3458(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 96u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U64(((uint32_t)(fp + 80)), sw_stfd(sw_lfd(REX_LOAD_U64((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x8ULL)))))))));
    (void)(({ uint32_t _c1 = ((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xCULL)))); uint32_t _c2 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82DC3478u; sub_82DBBE88(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82DD6188
extern "C" void sub_82DD6188(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    { double _rv = (({ ctx.lr = 0x82DD6198u; sub_82DD5FF8(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }) * sw_lfd(REX_LOAD_U64(0x82055C80U))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82DD6A48
extern "C" void sub_82DD6A48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_x = ctx.f1.f64;
  {
    double v1_t = sw_fcfid_bits(sw_fctidz_bits(a0_x));
    double v2_f = sw_fabs(a0_x);
    { ctx.f1.f64 = sw_fsel((-(v2_f)), a0_x, sw_fsel((sw_lfd(REX_LOAD_U64(0x8204C6C8U)) - v2_f), sw_fsel((v1_t - a0_x), v1_t, (sw_fcfid_bits(sw_fctidz_bits(a0_x)) + sw_lfd(REX_LOAD_U64(0x82000AF8U)))), a0_x)); return; }
  }
}
// Guest address 0x82DD6AA8
extern "C" void sub_82DD6AA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_x = ctx.f1.f64;
  {
    double v1_t = sw_fcfid_bits(sw_fctidz_bits(a0_x));
    double v2_f = sw_fsel((a0_x - v1_t), v1_t, (v1_t - sw_lfd(REX_LOAD_U64(0x82000AF8U))));
    (void)((v2_f = (sw_fsel((sw_lfd(REX_LOAD_U64(0x8204C6C8U)) - sw_fabs(a0_x)), v2_f, a0_x))));
    { ctx.f1.f64 = sw_fsel((-(sw_fabs(a0_x))), a0_x, v2_f); return; }
  }
}
// Guest address 0x82DE6BA0
extern "C" void sub_82DE6BA0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    if (((uint8_t)!sw_flt(sw_lfd(REX_LOAD_U64(a0_p)), sw_lfd(REX_LOAD_U64(0x82000B00U)))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x82E11398
extern "C" void sub_82E11398(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x194ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x82E16BF0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82E16BF0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82E16BF0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v1_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x4ULL)))))));
    uint32_t v2_u = ((uint32_t)REX_LOAD_U32(v1_p));
    REX_STORE_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0x4ULL))))), (uint32_t)(uint32_t)(((uint32_t)((v1_p) + (uint32_t)(((int32_t)0x4ULL))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)), (uint32_t)(uint32_t)(v2_u));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)))); return; }
  }
}
// Guest address 0x82E1CB68
extern "C" void sub_82E1CB68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(0x82000B00U)); return; }
  }
}
// Guest address 0x82E1CE38
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82E1CE38(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82E1CE38(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_ptr;
    uint64_t v3_value;
    (void)((v2_ptr = (uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u)))))));
    (void)((v3_value = (uint64_t)(((uint64_t)REX_LOAD_U64(((uint32_t)((((uint32_t)((v2_ptr) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 8u)))))));
    REX_STORE_U32(((uint32_t)((v1_self) + 4u)), (uint32_t)(uint32_t)(((uint32_t)(((uint32_t)((((uint32_t)((v2_ptr) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 8u))))));
    REX_STORE_U64(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)), (uint64_t)(uint64_t)(v3_value));
    { ctx.f1.f64 = sw_lfd(REX_LOAD_U64(((uint32_t)((((uint32_t)(fp + -2056))) + 0u)))); return; }
  }
}
// Guest address 0x82E202E8
extern "C" void sub_82E202E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    int32_t v1_idx = ({ int32_t _c1 = ((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x8ULL))))))))) + (uint32_t)((int32_t)(((int32_t)0x3CULL))))); ctx.r3.s64 = (int64_t)_c1; ctx.lr = 0x82E20308u; sub_82E28C70(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; });
    if (((uint8_t)(((int32_t)(v1_idx)) != ((int32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL)))))))))
    {
      { double _rv = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x34ULL)))))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(v1_idx)) * (uint32_t)((int32_t)(((int32_t)0x30ULL))))))))))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
    }
    { double _rv = sw_lfs(REX_LOAD_U32(0x82000B48U)); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E24ED0
extern "C" void sub_82E24ED0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  double a2_arg2 = ctx.f1.f64;
  {
    uint32_t v3_obj = a0_arg0;
    uint8_t v4_value;
    if (((uint8_t)((((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 4u)))))) == ((int32_t)(((int32_t)0x0ULL)))))) || (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 4u)))))) == ((int32_t)(((int32_t)0x1ULL)))))))))
      (void)((v4_value = (uint8_t)(((uint8_t)(((int32_t)0x1ULL))))));
    else
      (void)((v4_value = (uint8_t)(((uint8_t)(((int32_t)0x0ULL))))));
    if (((uint8_t)(((int32_t)(((int32_t)(v4_value)))) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      REX_STORE_U32(((uint32_t)((v3_obj) + 60u)), sw_stfs(a2_arg2));
      REX_STORE_U32(((uint32_t)((v3_obj) + 56u)), (uint32_t)(int32_t)(a1_arg1));
    }
  }
}
// Guest address 0x82E2D3D8
extern "C" void sub_82E2D3D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    (void)(({ uint32_t _c1 = ((uint32_t)(((uint32_t)((a0_arg0) + 4u)))); uint32_t _c2 = ((uint32_t)(((uint32_t)((a1_arg1) + 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82E2D408u; sub_82E1CF58(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
    { uint32_t _rv = a0_arg0; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.u64 = (uint64_t)(uint32_t)(uint32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E2D430
extern "C" void sub_82E2D430(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    REX_STORE_U32(((uint32_t)((v2_self) + 0u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 0u))))));
    (void)(({ uint32_t _c1 = ((uint32_t)((v2_self) + 4u)); uint32_t _c2 = ((uint32_t)((v3_ptr) + 4u)); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82E2D460u; sub_82E1E1D0(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)((v2_self) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 8u))))));
    { uint32_t _rv = a0_arg0; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.u64 = (uint64_t)(uint32_t)(uint32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E2DFD8
extern "C" void sub_82E2DFD8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    REX_STORE_U32(((uint32_t)((v1_ptr) + 16u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B48U))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_ptr) + 0u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_ptr) + 0u))))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v1_ptr) + 0u))))));
  }
}
// Guest address 0x82E2E000
extern "C" void sub_82E2E000(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  double a2_arg2 = ctx.f2.f64;
  double a3_arg3 = ctx.f3.f64;
  double a4_arg4 = ctx.f4.f64;
  {
    uint32_t v5_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v5_self) + 0u)), sw_stfs(a1_arg1));
    REX_STORE_U32(((uint32_t)((v5_self) + 4u)), sw_stfs(a2_arg2));
    REX_STORE_U32(((uint32_t)((v5_self) + 8u)), sw_stfs(a3_arg3));
    REX_STORE_U32(((uint32_t)((v5_self) + 16u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v5_self) + 12u)), sw_stfs(a4_arg4));
  }
}
// Guest address 0x82E2E020
extern "C" void sub_82E2E020(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_value = a1_arg1;
    REX_STORE_U32(((uint32_t)((v2_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_value) + 0u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_value) + 4u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_value) + 8u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_value) + 12u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 16u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_value) + 16u))))));
  }
}
// Guest address 0x82E2E050
extern "C" void sub_82E2E050(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    if (((uint8_t)(((uint32_t)(a0_arg0)) == ((uint32_t)(a1_arg1)))))
      { return; }
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 12u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 16u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 16u))))));
  }
}
// Guest address 0x82E2EE58
extern "C" void sub_82E2EE58(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82E2EE70u; sub_82E2B240(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; uint32_t _c2 = ((uint32_t)(0x8205AD30U)); int32_t _c3 = ((int32_t)0x0ULL); int32_t _c4 = ((int32_t)0x0ULL); ctx.r3.u64 = a1_arg1__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.s64 = (int64_t)_c3; ctx.r6.s64 = (int64_t)_c4; ctx.lr = 0x82E2EE88u; sub_82E26870(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E2F010
extern "C" void sub_82E2F010(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82E2F028u; sub_82E2B240(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; uint32_t _c2 = ((uint32_t)(0x8205ACFCU)); int32_t _c3 = ((int32_t)0x0ULL); int32_t _c4 = ((int32_t)0x0ULL); ctx.r3.u64 = a1_arg1__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.s64 = (int64_t)_c3; ctx.r6.s64 = (int64_t)_c4; ctx.lr = 0x82E2F040u; sub_82E26870(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E2F338
extern "C" void sub_82E2F338(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82E2F350u; sub_82E2B240(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; uint32_t _c2 = ((uint32_t)(0x8205AD24U)); int32_t _c3 = ((int32_t)0x0ULL); int32_t _c4 = ((int32_t)0x0ULL); ctx.r3.u64 = a1_arg1__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.s64 = (int64_t)_c3; ctx.r6.s64 = (int64_t)_c4; ctx.lr = 0x82E2F368u; sub_82E26870(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E2F750
extern "C" void sub_82E2F750(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82E2F768u; sub_82E2F010(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; uint32_t _c2 = ((uint32_t)(0x8205ACD8U)); int32_t _c3 = ((int32_t)0x0ULL); int32_t _c4 = ((int32_t)0x0ULL); ctx.r3.u64 = a1_arg1__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.s64 = (int64_t)_c3; ctx.r6.s64 = (int64_t)_c4; ctx.lr = 0x82E2F780u; sub_82E26870(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E2FAC8
extern "C" void sub_82E2FAC8(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82E2FAE0u; sub_82E2B240(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; uint32_t _c2 = ((uint32_t)(0x8205AD10U)); int32_t _c3 = ((int32_t)0x0ULL); int32_t _c4 = ((int32_t)0x0ULL); ctx.r3.u64 = a1_arg1__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.s64 = (int64_t)_c3; ctx.r6.s64 = (int64_t)_c4; ctx.lr = 0x82E2FAF8u; sub_82E26870(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E2FD68
extern "C" void sub_82E2FD68(PPCContext& __restrict ctx, uint8_t* base) {
  double a0_arg0 = ctx.f1.f64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ ctx.lr = 0x82E2FD80u; sub_82E2F010(ctx, base); (int32_t)ctx.r3.u64; }));
    (void)(({ int32_t _c1 = a1_arg1; uint32_t _c2 = ((uint32_t)(0x8205B0BCU)); int32_t _c3 = ((int32_t)0x0ULL); int32_t _c4 = ((int32_t)0x0ULL); ctx.r3.u64 = a1_arg1__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.s64 = (int64_t)_c3; ctx.r6.s64 = (int64_t)_c4; ctx.lr = 0x82E2FD98u; sub_82E26870(ctx, base); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E30BD0
extern "C" void sub_82E30BD0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    if (((uint8_t)(((uint32_t)(a0_arg0)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x82E30BF8u; sub_82E1CF58(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
      REX_STORE_U32(((uint32_t)(((a0_arg0)) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((a1_arg1)) + 4u))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E31168
extern "C" void sub_82E31168(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = a0_arg0;
    uint32_t v3_entry = (((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 48u))))) + (uint32_t)((((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x8ULL))))))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_entry) + 4u)))); return; }
  }
}
// Guest address 0x82E4CEB8
extern "C" void sub_82E4CEB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_d = (uint32_t)ctx.r3.u64;
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_d) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)(((int32_t)0x0ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_d) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)(((int32_t)0x4ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_d) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)(((int32_t)0x8ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_d) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)(((int32_t)0xCULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_d) + 0u))) + (uint32_t)(((int32_t)0x4ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)(((int32_t)0x10ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_d) + 0u))) + (uint32_t)(((int32_t)0x5ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)(((int32_t)0x14ULL))))))));
  }
}
// Guest address 0x82E4DC50
extern "C" void sub_82E4DC50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    double v1_temp_f13;
    (void)((v1_temp_f13 = (sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0xD4ULL)))))))))));
    if (sw_flt(v1_temp_f13, sw_lfs(REX_LOAD_U32(0x82000B48U))))
    {
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0xD4ULL)))))))); return; }
  }
}
// Guest address 0x82E4E0F0
extern "C" void sub_82E4E0F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_self = (uint32_t)ctx.r4.u64;
  int32_t a2_index = (int32_t)ctx.r5.u64;
  {
    uint32_t v3_obj = a1_self;
    uint32_t v4_elem = ((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 196u))))) + (uint32_t)(a2_index) * 24u));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_elem) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_elem) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_elem) + 8u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_elem) + 12u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x4ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_elem) + 16u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x5ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_elem) + 20u))))));
  }
}
// Guest address 0x82E4F790
extern "C" void sub_82E4F790(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  {
    { ctx.f1.f64 = sw_rs((a0_arg0 * a0_arg0)); return; }
  }
}
// Guest address 0x82E4F798
extern "C" void sub_82E4F798(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_a = ctx.f1.f64;
  double a1_b = ctx.f2.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    { double _rv = (sw_rs(({ double _t5 = ((sw_rs(({ double _c1 = (sw_rs(({ double _t2 = (sw_rs((a0_a / a1_b))); double _t3 = (sw_lfs(REX_LOAD_U32(0x82000AE4U))); double _t4 = _t2 + _t3; _t2 != _t2 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t2) | 0x0008000000000000ull) : _t3 != _t3 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t3) | 0x0008000000000000ull) : _t4; }))); ctx.f1.f64 = _c1; ctx.lr = 0x82E4F7C0u; sub_82DD6AA8(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; })))); double _t6 = (a1_b); double _t7 = _t5 * _t6; _t5 != _t5 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t5) | 0x0008000000000000ull) : _t6 != _t6 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t6) | 0x0008000000000000ull) : _t7; }))); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E4FA80
extern "C" void sub_82E4FA80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    double v3_a1_unk04;
    double v4_a2_unk08;
    double v5_a1_unk08;
    double v6_a2_unk04;
    double v7_a2_unk00;
    double v8_a1_unk00;
    (void)((v3_a1_unk04 = (sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u)))))));
    (void)((v4_a2_unk08 = (sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + 8u)))))));
    (void)((v5_a1_unk08 = (sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u)))))));
    (void)((v6_a2_unk04 = (sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + 4u)))))));
    (void)((v7_a2_unk00 = (sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + 0u)))))));
    (void)((v8_a1_unk00 = (sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u)))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), sw_stfs((sw_rs(std::fma(v4_a2_unk08, v3_a1_unk04, -((sw_rs(({ double _t1 = (v6_a2_unk04); double _t2 = (v5_a1_unk08); double _t3 = _t1 * _t2; _t2 != _t2 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t2) | 0x0008000000000000ull) : _t1 != _t1 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t1) | 0x0008000000000000ull) : _t3; })))))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs((sw_rs(std::fma(v8_a1_unk00, v6_a2_unk04, -((sw_rs(({ double _t4 = (v7_a2_unk00); double _t5 = (v3_a1_unk04); double _t6 = _t4 * _t5; _t4 != _t4 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t4) | 0x0008000000000000ull) : _t5 != _t5 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t5) | 0x0008000000000000ull) : _t6; })))))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs((sw_rs(std::fma(v7_a2_unk00, v5_a1_unk08, -((sw_rs(({ double _t7 = (v8_a1_unk00); double _t8 = (v4_a2_unk08); double _t9 = _t7 * _t8; _t7 != _t7 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t7) | 0x0008000000000000ull) : _t8 != _t8 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t8) | 0x0008000000000000ull) : _t9; })))))))));
  }
}
// Guest address 0x82E51638
extern "C" void sub_82E51638(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_o = (uint32_t)ctx.r3.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_o) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B48U))));
    REX_STORE_U32(((uint32_t)((a0_o) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_o) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_o) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_o) + 0u))))));
  }
}
// Guest address 0x82E53CB0
extern "C" void sub_82E53CB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  uint32_t a1_base = (uint32_t)ctx.r4.u64;
  double a2_a = ctx.f1.f64;
  double a3_b = ctx.f2.f64;
  double a4_c = ctx.f3.f64;
  {
    int32_t v5_n = ((int32_t)REX_LOAD_U32(a0_p));
    uint32_t v6_dst = ((uint32_t)((a1_base) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(v5_n)) * (uint32_t)((int32_t)(((int32_t)0x3ULL)))))) * 4u));
    REX_STORE_U32(((uint32_t)((v6_dst) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(a2_a));
    REX_STORE_U32(((uint32_t)((v6_dst) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(a3_b));
    REX_STORE_U32(((uint32_t)((v6_dst) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(a4_c));
    REX_STORE_U32(a0_p, (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(a0_p)))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
  }
}
// Guest address 0x82E53CE0
extern "C" void sub_82E53CE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  double a1_arg1 = ctx.f2.f64;
  double a2_arg2 = ctx.f3.f64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  {
    double v4_diff1 = sw_rs((a1_arg1 - sw_lfs(REX_LOAD_U32(((uint32_t)((a3_arg3) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    double v5_diff2 = sw_rs((a2_arg2 - sw_lfs(REX_LOAD_U32(((uint32_t)((a3_arg3) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    double v6_diff0 = sw_rs((a0_arg0 - sw_lfs(REX_LOAD_U32(((uint32_t)((a3_arg3) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    { ctx.f1.f64 = sw_rs(std::fma(v6_diff0, v6_diff0, ((sw_rs(std::fma(v5_diff2, v5_diff2, (sw_rs((v4_diff1 * v4_diff1))))))))); return; }
  }
}
// Guest address 0x82E548E0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82E548E0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82E548E0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  {
    double v1_r;
    if (sw_flt(a0_arg0, sw_lfs(REX_LOAD_U32(0x82000B48U))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B48U)); return; }
    }
    (void)((v1_r = (a0_arg0)));
    if (sw_fgt(a0_arg0, sw_lfs(REX_LOAD_U32(0x82000B34U))))
    {
      (void)((v1_r = (sw_lfs(REX_LOAD_U32(0x82000B34U)))));
    }
    { ctx.f1.f64 = v1_r; return; }
  }
}
// Guest address 0x82E67998
extern "C" void sub_82E67998(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B48U)); return; }
  }
}
// Guest address 0x82E82AE8
extern "C" void sub_82E82AE8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_ptr = ((uint32_t)(((uint32_t)((v1_self) + 292u))));
    if (sw_flt(sw_lfs(REX_LOAD_U32(v2_ptr)), sw_lfs(REX_LOAD_U32(0x82000B48U))))
    {
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)(v2_ptr))); return; }
  }
}
// Guest address 0x82E834A8
extern "C" void sub_82E834A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_p = a0_a;
    uint32_t v3_q = a1_b;
    REX_STORE_U32(((uint32_t)((v3_q) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_p) + (uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x35ULL))))) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_q) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_p) + (uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x34ULL))))) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_q) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_p) + (uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x33ULL))))) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_q) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_p) + (uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x32ULL))))) * 4u))))));
  }
}
// Guest address 0x82E84588
extern "C" void sub_82E84588(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    uint16_t v2_v = ((uint16_t)REX_LOAD_U16((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x14ULL)))))));
    if (((uint8_t)(((int32_t)(((int32_t)(v2_v)))) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint16_t v3_nv = ((uint16_t)((((int32_t)((uint32_t)((int32_t)(((int32_t)(v2_v)))) + (uint32_t)((int32_t)(((int32_t)0xFFFFULL))))))));
      uint32_t v4_base = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xCULL)))))));
      REX_STORE_U16((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x14ULL))))), (uint16_t)(uint16_t)(v3_nv));
      uint32_t v5_e = ((uint32_t)REX_LOAD_U32((((uint32_t)((v4_base) + (uint32_t)((sw_shlu32((uint32_t)(((uint32_t)(v3_nv))), (uint32_t)(((int32_t)0x2ULL))))))))));
      REX_STORE_U32(v5_e, sw_stfs(a1_f));
    }
  }
}
// Guest address 0x82E845B8
extern "C" void sub_82E845B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_value = ctx.f1.f64;
  {
    uint16_t v2_v0;
    uint32_t v3_base;
    (void)((v2_v0 = (uint16_t)(((uint16_t)REX_LOAD_U16(((((uint32_t)(((a0_arg0)) + (uint32_t)(((int32_t)0x14ULL)))))))))));
    if (((uint8_t)(((int32_t)(((int32_t)(v2_v0)))) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      (void)((v3_base = (uint32_t)(((uint32_t)REX_LOAD_U32(((((uint32_t)(((a0_arg0)) + (uint32_t)(((int32_t)0xCULL)))))))))));
      (void)(({ uint16_t _t1 = v2_v0; v2_v0 = ((uint16_t)((uint32_t)(_t1) - 1u)); _t1; }));
      REX_STORE_U16(((((uint32_t)(((a0_arg0)) + (uint32_t)(((int32_t)0x14ULL)))))), (uint16_t)(uint16_t)(v2_v0));
      REX_STORE_U64((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_base) + (uint32_t)(v2_v0) * 4u))))), sw_stfd(a1_value));
    }
  }
}
// Guest address 0x82E84690
extern "C" void sub_82E84690(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    uint32_t v2_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 0u))));
    REX_STORE_U8(((uint32_t)((v1_self) + 24u)), (uint8_t)(int8_t)(((int8_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((v1_self) + 16u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 0u)))))) + (uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 4u))))))))));
    (void)(({ uint32_t _t1 = (((uint32_t)((v2_ptr) + 4u))); int32_t _t2 = (int32_t)REX_LOAD_U32(_t1); int32_t _t3 = (int32_t)((int32_t)((uint32_t)((int32_t)(_t2)) + (uint32_t)((int32_t)(((int32_t)0x4ULL))))); REX_STORE_U32(_t1, (uint32_t)_t3); _t3; }));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 16u))))))))); return; }
  }
}
// Guest address 0x82E87680
extern "C" void sub_82E87680(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs((-(sw_rs(0x1.0624de0000000p-10)))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_rs(0x0.0p+0)));
  }
}
// Guest address 0x82E876A8
extern "C" void sub_82E876A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_dst = (uint32_t)ctx.r3.u64;
  uint32_t a1_src = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_dst) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + 12u))))));
    REX_STORE_U32(((uint32_t)((a0_dst) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_dst) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_dst) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + 8u))))));
  }
}
// Guest address 0x82E876D0
extern "C" void sub_82E876D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_ptr1 = a1_arg1;
    REX_STORE_U32(((uint32_t)((v2_ptr) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x82060758U))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr1) + 0u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr1) + 4u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr1) + 8u))))));
  }
}
// Guest address 0x82E876F8
extern "C" void sub_82E876F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  double a2_f = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(a2_f));
    REX_STORE_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
}
// Guest address 0x82E87AC0
extern "C" void sub_82E87AC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_a) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_b) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_a) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_b) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_a) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_b) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_a) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_b) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
}
// Guest address 0x82E87BE8
extern "C" void sub_82E87BE8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    double v2_dx = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))) - sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    double v3_t = sw_rs((v2_dx * v2_dx));
    double v4_dy = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))) - sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    double v5_u = sw_rs((v4_dy * v4_dy));
    double v6_s = sw_rs((v3_t + v5_u));
    double v7_dz = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))) - sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    { ctx.f1.f64 = sw_rs(-std::fma(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))), -((sw_rs(std::fma(v7_dz, v7_dz, (v6_s))))))); return; }
  }
}
// Guest address 0x82E8C898
extern "C" void sub_82E8C898(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    double v1_f = sw_lfs(REX_LOAD_U32(0x82000C18U));
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xCULL))))), sw_stfs(v1_f));
  }
}
// Guest address 0x82E8CDE8
extern "C" void sub_82E8CDE8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xCULL))))))); return; }
  }
}
// Guest address 0x82E8CDF0
extern "C" void sub_82E8CDF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    if (sw_flt(a1_arg1, sw_lfs(REX_LOAD_U32(0x82000B48U))))
    {
      REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B48U))));
      { return; }
    }
    REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x82E8CE68
extern "C" void sub_82E8CE68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_p = a0_arg0;
    REX_STORE_U32(((uint32_t)((v1_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((v1_p) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    double v2_f = sw_lfs(REX_LOAD_U32(0x82000C18U));
    REX_STORE_U32(((uint32_t)((v1_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0xCULL))))), sw_stfs(v2_f));
  }
}
// Guest address 0x82E8D238
extern "C" void sub_82E8D238(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v3_self = ((uint32_t)(a0_arg0));
    (void)(({ ctx.lr = 0x82E8D254u; sub_82E8C8B8(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)((v3_self) + 0u)), (uint32_t)(uint32_t)(a1_arg1));
    REX_STORE_U32(((uint32_t)((v3_self) + 8u)), (uint32_t)(uint32_t)(a2_arg2));
    REX_STORE_U32(((uint32_t)((v3_self) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x8200521CU))));
    { ctx.r1.u64 = sp0; ctx.lr = lr0; return; }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E8D278
extern "C" void sub_82E8D278(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  int32_t a1_a = (int32_t)ctx.r4.u64;
  int32_t a2_c = (int32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_self; ctx.r3.u64 = a0_self__raw; ctx.lr = 0x82E8D294u; sub_82E8CE88(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32(((uint32_t)((a0_self) + 0u)), (uint32_t)(int32_t)(a1_a));
    REX_STORE_U32(((uint32_t)((a0_self) + 8u)), (uint32_t)(int32_t)(a2_c));
    REX_STORE_U32(((uint32_t)((a0_self) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x8200521CU))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82E9CD60
extern "C" void sub_82E9CD60(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 72u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x3ULL))))))) + (uint32_t)((int32_t)(a2_arg2))))) * 4u)))); return; }
  }
}
// Guest address 0x82E9CD80
extern "C" void sub_82E9CD80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  int32_t a1_i = (int32_t)ctx.r4.u64;
  uint32_t a2_out = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_base = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x48ULL)))))));
    uint32_t v4_e = ((uint32_t)((v3_base) + (uint32_t)(((int32_t)((uint32_t)((int32_t)((((int32_t)((uint32_t)((int32_t)(a1_i)) * (uint32_t)((int32_t)(((int32_t)0x3ULL)))))))) * (uint32_t)((int32_t)(((int32_t)0x4ULL))))))));
    REX_STORE_U32(((uint32_t)((a2_out) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(v4_e))));
    REX_STORE_U32(((uint32_t)((a2_out) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((v4_e) + (uint32_t)(((int32_t)0x4ULL)))))))));
    REX_STORE_U32(((uint32_t)((a2_out) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((v4_e) + (uint32_t)(((int32_t)0x8ULL)))))))));
  }
}
// Guest address 0x82EA0168
extern "C" void sub_82EA0168(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  double a1_arg1 = ctx.f2.f64;
  {
    { ctx.f1.f64 = sw_rs(((sw_rs(((sw_rs(((sw_rs((a0_arg0 * a0_arg0))) * a0_arg0))) * a1_arg1))) * sw_lfs(REX_LOAD_U32(0x82060C38U)))); return; }
  }
}
// Guest address 0x82EA0188
extern "C" void sub_82EA0188(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  double a1_arg1 = ctx.f2.f64;
  {
    { ctx.f1.f64 = sw_rs((a1_arg1 / (sw_rs(((sw_rs(((sw_rs((a0_arg0 * a0_arg0))) * a0_arg0))) * sw_lfs(REX_LOAD_U32(0x82060C38U))))))); return; }
  }
}
// Guest address 0x82EA01A8
extern "C" void sub_82EA01A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    double v2_ret;
    double v3_value;
    uint32_t v4_ptr = a0_arg0;
    (void)((v3_value = (sw_lfs(REX_LOAD_U32(0x82000B34U)))));
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr) + 0u)))))) != ((uint32_t)(((uint32_t)0x0ULL))))))
    {
      (void)((v3_value = (sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr) + 0u)))))));
    }
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr) + 4u)))))) != ((uint32_t)(((uint32_t)0x0ULL))))))
    {
      (void)((v3_value = sw_rs(({ double _t1 = (v3_value); double _t2 = (sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr) + 4u))))); double _t3 = _t1 * _t2; _t2 != _t2 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t2) | 0x0008000000000000ull) : _t1 != _t1 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t1) | 0x0008000000000000ull) : _t3; }))));
    }
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr) + 8u)))))) != ((uint32_t)(((uint32_t)0x0ULL))))))
    {
      (void)((v2_ret = (sw_rs(({ double _t7 = ((sw_rs(({ double _t4 = (sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr) + 8u))))); double _t5 = (v3_value); double _t6 = _t4 * _t5; _t4 != _t4 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t4) | 0x0008000000000000ull) : _t5 != _t5 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t5) | 0x0008000000000000ull) : _t6; })))); double _t8 = (a1_arg1); double _t9 = _t7 * _t8; _t7 != _t7 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t7) | 0x0008000000000000ull) : _t8 != _t8 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t8) | 0x0008000000000000ull) : _t9; })))));
    }
    else
    {
      (void)((v2_ret = (sw_rs(({ double _t10 = (v3_value); double _t11 = (a1_arg1); double _t12 = _t10 * _t11; _t10 != _t10 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t10) | 0x0008000000000000ull) : _t11 != _t11 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t11) | 0x0008000000000000ull) : _t12; })))));
    }
    { ctx.f1.f64 = v2_ret; return; }
  }
}
// Guest address 0x82EA03F8
extern "C" void sub_82EA03F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_a = ctx.f1.f64;
  double a1_b = ctx.f2.f64;
  double a2_c = ctx.f3.f64;
  {
    double v3_x = sw_rs(sw_fabs(a1_b));
    double v4_t = sw_rs(({ double _t1 = (v3_x); double _t2 = (a0_a); double _t3 = _t1 * _t2; _t1 != _t1 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t1) | 0x0008000000000000ull) : _t2 != _t2 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t2) | 0x0008000000000000ull) : _t3; }));
    double v5_u = sw_rs(({ double _t4 = (v4_t); double _t5 = (a0_a); double _t6 = _t4 * _t5; _t5 != _t5 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t5) | 0x0008000000000000ull) : _t4 != _t4 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t4) | 0x0008000000000000ull) : _t6; }));
    double v6_v = sw_rs(({ double _t7 = (v5_u); double _t8 = (sw_lfs(REX_LOAD_U32(0x82060C40U))); double _t9 = _t7 * _t8; _t7 != _t7 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t7) | 0x0008000000000000ull) : _t8 != _t8 ? __builtin_bit_cast(double, __builtin_bit_cast(uint64_t, _t8) | 0x0008000000000000ull) : _t9; }));
    { ctx.f1.f64 = sw_rs((a2_c / v6_v)); return; }
  }
}
// Guest address 0x82EA04E0
extern "C" void sub_82EA04E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    REX_STORE_U32(((uint32_t)((v1_ptr) + 48u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 0u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 4u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 8u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 12u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 16u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 20u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 24u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 28u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 32u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 44u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 40u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 36u)), sw_stfs(sw_rs(0x0.0p+0)));
  }
}
// Guest address 0x82EA0B78
extern "C" void sub_82EA0B78(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t a0_p__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs((-(({ double _t1 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x24ULL))))))); __asm__ volatile("" : "+x"(_t1)); _t1; })))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs((-(({ double _t2 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x28ULL))))))); __asm__ volatile("" : "+x"(_t2)); _t2; })))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs((-(({ double _t3 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2CULL))))))); __asm__ volatile("" : "+x"(_t3)); _t3; })))));
    (void)(({ uint32_t _c4 = a0_p; uint32_t _c5 = ((uint32_t)(fp + 80)); ctx.r3.u64 = a0_p__raw; ctx.r4.u64 = (uint64_t)_c5; ctx.lr = 0x82EA0BB0u; sub_82EA06F0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82EA1070
extern "C" void sub_82EA1070(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint8_t a1_arg1 = (uint8_t)ctx.r4.u64;
  {
    if (((uint8_t)(((int32_t)(((int32_t)(a1_arg1)))) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint32_t v2_ptr = a0_arg0;
      REX_STORE_U32(((uint32_t)((v2_ptr) + 48u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B48U))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 16u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 20u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 24u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 28u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 32u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 44u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 40u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
      REX_STORE_U32(((uint32_t)((v2_ptr) + 36u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 48u))))));
    }
  }
}
// Guest address 0x82EAD240
extern "C" void sub_82EAD240(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  int32_t a2_c = (int32_t)ctx.r5.u64;
  const uint64_t a2_c__raw = ctx.r5.u64;
  int32_t a3_d = (int32_t)ctx.r6.u64;
  const uint64_t a3_d__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 160u;  // original frame: stwu r1,-160(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 160u;  // r1 inside the body; frame objects live at fp+off
  {
    (void)(({ uint32_t _c1 = a0_a; uint32_t _c2 = ((uint32_t)(fp + 80)); ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82EAD264u; sub_82EB10F0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x6ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x16CULL)))))))));
    (void)(({ uint32_t _c3 = ((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u)); uint32_t _c4 = ((uint32_t)(fp + 80)); int32_t _c5 = a2_c; int32_t _c6 = a3_d; int32_t _c7 = ((int32_t)((uint32_t)((int32_t)(a3_d)) + (uint32_t)((int32_t)(((int32_t)0x24ULL))))); int32_t _c8 = ((int32_t)((uint32_t)((int32_t)(a3_d)) + (uint32_t)((int32_t)(((int32_t)0x18ULL))))); ctx.r3.u64 = (uint64_t)_c3; ctx.r4.u64 = (uint64_t)_c4; ctx.r5.u64 = a2_c__raw; ctx.r6.u64 = a3_d__raw; ctx.r7.s64 = (int64_t)_c7; ctx.r8.s64 = (int64_t)_c8; ctx.lr = 0x82EAD288u; sub_82EAC860(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82EB16E8
extern "C" void sub_82EB16E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x82EB1700u; sub_82757E70(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 136u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 116u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 120u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 124u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 128u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 132u)), sw_stfs(sw_rs(0x0.0p+0)));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82EB23C0
extern "C" void sub_82EB23C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a1_arg1) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 1184u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 1188u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 1192u))))));
  }
}
// Guest address 0x82EB3520
extern "C" void sub_82EB3520(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  uint32_t a4_arg4 = (uint32_t)ctx.r7.u64;
  {
    uint32_t v5_self = a0_arg0;
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_self) + 1228u))))));
    REX_STORE_U32(a2_arg2, (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v5_self) + 1232u))))));
    REX_STORE_U32(a3_arg3, (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v5_self) + 1236u))))));
    if (((uint8_t)(((uint32_t)(a4_arg4)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      REX_STORE_U32(a4_arg4, (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v5_self) + 1148u))))));
    }
  }
}
// Guest address 0x82EB50B8
extern "C" void sub_82EB50B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x494ULL))))), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B48U))));
    uint32_t v1_o = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x360ULL)))))));
    (void)(({ uint32_t _c1 = v1_o; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v1_o))) + (uint32_t)(((int32_t)0x81ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82EB5BD8
extern "C" void sub_82EB5BD8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B48U)); return; }
  }
}
// Guest address 0x82EB8688
extern "C" void sub_82EB8688(PPCContext& __restrict ctx, uint8_t* base) {
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ uint32_t _c1 = a0_arg0; uint32_t _c2 = ((uint32_t)(((int32_t)0x1ULL))); double _c3 = a1_arg1; uint32_t _c4 = ((uint32_t)(((int32_t)0x0ULL))); uint32_t _c5 = ((uint32_t)(((int32_t)0x0ULL))); uint32_t _c6 = ((uint32_t)(((int32_t)0x1ULL))); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.r6.u64 = (uint64_t)_c4; ctx.r7.u64 = (uint64_t)_c5; ctx.r8.u64 = (uint64_t)_c6; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82EB8478(ctx, base); (uint32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82EB86A0
extern "C" void sub_82EB86A0(PPCContext& __restrict ctx, uint8_t* base) {
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  uint32_t a4_arg4 = (uint32_t)ctx.r7.u64;
  const uint64_t a4_arg4__raw = ctx.r7.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    (void)(({ uint32_t _c1 = a0_arg0; uint32_t _c2 = ((uint32_t)(((int32_t)0x0ULL))); double _c3 = a1_arg1; uint32_t _c4 = a2_arg2; uint32_t _c5 = a3_arg3; uint32_t _c6 = a4_arg4; ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.f1.f64 = _c3; ctx.r6.u64 = a2_arg2__raw; ctx.r7.u64 = a3_arg3__raw; ctx.r8.u64 = a4_arg4__raw; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82EB8478(ctx, base); (uint32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82EC3B10
extern "C" void sub_82EC3B10(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_out = (uint32_t)ctx.r3.u64;
  uint32_t a1_object = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_v = (((uint32_t)((a1_object) + (uint32_t)(((int32_t)0x806CULL)))));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_v) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_v) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_v) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
}
// Guest address 0x82EE7C30
extern "C" void sub_82EE7C30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B34U)); return; }
  }
}
// Guest address 0x82EE7DF0
extern "C" void sub_82EE7DF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_value = a1_arg1;
    REX_STORE_U32(((uint32_t)((v3_value) + 4u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 20u))))));
    REX_STORE_U32(((uint32_t)((v3_value) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 24u))))));
    REX_STORE_U32(((uint32_t)((v3_value) + 12u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 28u))))));
    REX_STORE_U32(((uint32_t)((v3_value) + 0u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 16u))))));
    REX_STORE_U32(((uint32_t)((v3_value) + 24u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 36u))))));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
  }
}
// Guest address 0x82EE9630
extern "C" void sub_82EE9630(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    double v2_value;
    REX_STORE_U32(((uint32_t)((v1_self) + 4u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v1_self) + 8u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    (void)((v2_value = (sw_lfs(REX_LOAD_U32(0x8200138CU)))));
    REX_STORE_U32(((uint32_t)((v1_self) + 12u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v1_self) + 20u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((v1_self) + 16u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
  }
}
// Guest address 0x82EE97B0
extern "C" void sub_82EE97B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr = a0_arg0;
    double v2_value;
    REX_STORE_U32(((uint32_t)((v1_ptr) + 0u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 4u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    (void)((v2_value = (sw_lfs(REX_LOAD_U32(0x8200138CU)))));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 8u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 20u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 12u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v1_ptr) + 16u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
  }
}
// Guest address 0x82EFE030
extern "C" void sub_82EFE030(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  int32_t a2_c = (int32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 12u)), (uint32_t)(int32_t)(a2_c));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    (void)(({ uint32_t _c1 = a0_a; uint32_t _c2 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82EFE064u; sub_82EFEDA8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F05218
extern "C" void sub_82F05218(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    int32_t v1_obj = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x20ULL)))))));
    if (((uint8_t)(((int32_t)(v1_obj)) != ((int32_t)(((int32_t)0x0ULL))))))
    {
      { double _rv = ({ int32_t _c1 = v1_obj; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)(v1_obj))))) + (uint32_t)(((int32_t)0x1CULL)) * 4u)))); ctx.r3.s64 = (int64_t)_c1; ctx.ctr.u64 = _f2; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
    }
    { double _rv = sw_lfs(REX_LOAD_U32(0x82000B48U)); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F21F18
extern "C" void sub_82F21F18(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a1_arg1;
    double v3_value0 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 20u))));
    double v4_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 24u))));
    double v5_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 28u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), sw_stfs(v3_value0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(v4_value1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(v5_value2));
  }
}
// Guest address 0x82F22168
extern "C" void sub_82F22168(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x80ULL))))))); return; }
  }
}
// Guest address 0x82F22380
extern "C" void sub_82F22380(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a1_arg1;
    double v3_value0 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 132u))));
    double v4_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 136u))));
    double v5_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 140u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v3_value0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v4_value1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v5_value2));
  }
}
// Guest address 0x82F26498
extern "C" void sub_82F26498(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_ptr2 = a1_arg1;
    REX_STORE_U32(((uint32_t)((v2_ptr) + 104u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 0u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 108u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 4u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 112u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 8u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 116u)), (uint32_t)(int32_t)(((int32_t)0x1ULL)));
  }
}
// Guest address 0x82F269C8
extern "C" void sub_82F269C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1EULL)) * 4u)))); return; }
  }
}
// Guest address 0x82F30EA0
extern "C" void sub_82F30EA0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_ptr2 = a1_arg1;
    REX_STORE_U32(((uint32_t)((v3_ptr2) + 0u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 8u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr2) + 4u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 12u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr2) + 8u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 16u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr2) + 12u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 20u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr2) + 16u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v3_ptr2) + 20u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 28u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr2) + 24u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 32u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr2) + 28u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 36u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr2) + 32u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 40u))))));
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
  }
}
// Guest address 0x82F363C8
extern "C" void sub_82F363C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    double v3_value2;
    uint32_t v4_ptr1 = a1_arg1;
    double v5_value;
    double v6_value1;
    (void)((v5_value = (sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr1) + 0u)))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 0u)), sw_stfs(v5_value));
    (void)((v6_value1 = (sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr1) + 4u)))))));
    (void)((v3_value2 = (sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr1) + 8u)))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 4u)), sw_stfs(v6_value1));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 8u)), sw_stfs(v3_value2));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 12u)), sw_stfs(sw_rs(0x0.0p+0)));
  }
}
// Guest address 0x82F39BC0
extern "C" void sub_82F39BC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_o = ({ ctx.lr = 0x82F39BD8u; sub_82FB4908(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    uint32_t v2_vt = ((uint32_t)REX_LOAD_U32(v1_o));
    (void)(({ uint32_t _c1 = v1_o; double _c2 = a0_f; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_vt) + (uint32_t)(((int32_t)0x1FULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.lr = 0x82F39BECu; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F42B40
extern "C" void sub_82F42B40(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    double v2_value0 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 456u))));
    double v3_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 460u))));
    double v4_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 464u))));
    double v5_value3 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 468u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), sw_stfs(v2_value0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(v3_value1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(v4_value2));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), sw_stfs(v5_value3));
  }
}
// Guest address 0x82F42B68
extern "C" void sub_82F42B68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    double v2_value0 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 268u))));
    double v3_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 272u))));
    double v4_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 276u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), sw_stfs(v2_value0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(v3_value1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(v4_value2));
  }
}
// Guest address 0x82F42B88
extern "C" void sub_82F42B88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_dst = (uint32_t)ctx.r3.u64;
  uint32_t a1_src = (uint32_t)ctx.r4.u64;
  {
    double v2_x = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 280u))) + 0u))));
    double v3_y = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 280u))) + 4u))));
    double v4_z = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 280u))) + 8u))));
    double v5_w = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 280u))) + 12u))));
    REX_STORE_U32(((uint32_t)((a0_dst) + 0u)), sw_stfs(v2_x));
    REX_STORE_U32(((uint32_t)((a0_dst) + 4u)), sw_stfs(v3_y));
    REX_STORE_U32(((uint32_t)((a0_dst) + 8u)), sw_stfs(v4_z));
    REX_STORE_U32(((uint32_t)((a0_dst) + 12u)), sw_stfs(v5_w));
  }
}
// Guest address 0x82F42BB0
extern "C" void sub_82F42BB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1E0ULL))))))); return; }
  }
}
// Guest address 0x82F42BC0
extern "C" void sub_82F42BC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_dst = (uint32_t)ctx.r3.u64;
  uint32_t a1_src = (uint32_t)ctx.r4.u64;
  {
    double v2_a = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x79ULL)) * 4u))));
    double v3_b = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x7AULL)) * 4u))));
    double v4_c = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x7BULL)) * 4u))));
    if (((uint8_t)((((int32_t)(((int32_t)(((int32_t)sw_fctiwz(v2_a)))) & ((int32_t)(((int32_t)0x1ULL)))))) != 0)))
    {
      REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v2_a));
    }
    else
    {
      REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v2_a));
    }
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v3_b));
    double v5_c_c38 = v4_c;
    REX_STORE_U32(((uint32_t)((a0_dst) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v5_c_c38));
  }
}
// Guest address 0x82F42BE8
extern "C" void sub_82F42BE8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x19CULL))))))); return; }
  }
}
// Guest address 0x82F42D80
extern "C" void sub_82F42D80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1D8ULL)))))))); return; }
  }
}
// Guest address 0x82F42DE8
extern "C" void sub_82F42DE8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1DCULL)))))))); return; }
  }
}
// Guest address 0x82F42E58
extern "C" void sub_82F42E58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1F0ULL))))))); return; }
  }
}
// Guest address 0x82F42E60
extern "C" void sub_82F42E60(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x7CULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82F42E68
extern "C" void sub_82F42E68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1F4ULL))))))); return; }
  }
}
// Guest address 0x82F42E70
extern "C" void sub_82F42E70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 500u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x82F42E78
extern "C" void sub_82F42E78(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x17CULL))))))); return; }
  }
}
// Guest address 0x82F42E88
extern "C" void sub_82F42E88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1F8ULL))))))); return; }
  }
}
// Guest address 0x82F42F18
extern "C" void sub_82F42F18(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x204ULL))))), sw_stfs(a1_f));
    (void)(({ uint32_t _c1 = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xECULL))))))); int32_t _c2 = ((int32_t)0xBULL); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.lr = 0x82F42F3Cu; sub_82F683A0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ uint32_t _c3 = ((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x4ULL)))); int32_t _c4 = ((int32_t)0x2ULL); int32_t _c5 = ((int32_t)0x0ULL); uint32_t _c6 = 0x82ED0878U; ctx.r3.u64 = (uint64_t)_c3; ctx.r4.s64 = (int64_t)_c4; ctx.r5.s64 = (int64_t)_c5; ctx.r6.u64 = (uint64_t)_c6; ctx.lr = 0x82F42F54u; sub_82F6CBD8(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F42F68
extern "C" void sub_82F42F68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1FCULL))))))); return; }
  }
}
// Guest address 0x82F42F70
extern "C" void sub_82F42F70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x7FULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82F45438
extern "C" void sub_82F45438(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = ((uint32_t)(((uint32_t)((v2_self) + 308u))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x3ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((v2_self) + 456u))) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 0u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((v2_self) + 456u))) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 4u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((v2_self) + 456u))) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 8u))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((v2_self) + 456u))) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 12u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 16u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 16u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F44F98(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F45620
extern "C" void sub_82F45620(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_self = ((uint32_t)(a0_arg0));
    uint32_t v3_ptr = ((uint32_t)(a1_arg1));
    REX_STORE_U32(((uint32_t)((v2_self) + 268u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 0u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 272u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 276u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 8u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 364u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 364u)))))) + (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    (void)(({ uint32_t _c1 = v2_self; ctx.r3.u64 = (uint64_t)_c1; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F45118(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F47488
extern "C" void sub_82F47488(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_dst = (uint32_t)ctx.r3.u64;
  uint32_t a1_src = (uint32_t)ctx.r4.u64;
  {
    double v2_x = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 160u))) + 0u))));
    double v3_y = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 160u))) + 4u))));
    double v4_z = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 160u))) + 8u))));
    double v5_w = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_src) + 160u))) + 12u))));
    REX_STORE_U32(((uint32_t)((a0_dst) + 0u)), sw_stfs(v2_x));
    REX_STORE_U32(((uint32_t)((a0_dst) + 4u)), sw_stfs(v3_y));
    REX_STORE_U32(((uint32_t)((a0_dst) + 8u)), sw_stfs(v4_z));
    REX_STORE_U32(((uint32_t)((a0_dst) + 12u)), sw_stfs(v5_w));
  }
}
// Guest address 0x82F48ED8
extern "C" void sub_82F48ED8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B48U)); return; }
  }
}
// Guest address 0x82F48EF8
extern "C" void sub_82F48EF8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_o = (uint32_t)ctx.r3.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_o) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B48U))));
    REX_STORE_U32(((uint32_t)((a0_o) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_o) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_o) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_o) + 0u))))));
  }
}
// Guest address 0x82F63318
extern "C" void sub_82F63318(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_obj = ((uint32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x18ULL)))))));
    (void)(({ uint32_t _c1 = a0_self; uint32_t _c2 = v2_obj; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(v2_obj))) + (uint32_t)(((int32_t)0x35ULL)) * 4u)))); ctx.r3.u64 = a0_self__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.ctr.u64 = _f3; ctx.lr = 0x82F63340u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0xCULL))))), sw_stfs((-(({ double _t4 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_self) + (uint32_t)(((int32_t)0xCULL))))))); __asm__ volatile("" : "+x"(_t4)); _t4; })))));
    { uint32_t _rv = a0_self; ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.u64 = (uint64_t)(uint32_t)(uint32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F642F8
extern "C" void sub_82F642F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x7ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82F644F0
extern "C" void sub_82F644F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_out = (uint32_t)ctx.r3.u64;
  uint32_t a1_in = (uint32_t)ctx.r4.u64;
  {
    double v2_x = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_in) + (uint32_t)(((int32_t)0x12ULL)) * 4u))));
    double v3_y = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_in) + (uint32_t)(((int32_t)0x13ULL)) * 4u))));
    double v4_z = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_in) + (uint32_t)(((int32_t)0x14ULL)) * 4u))));
    if (((uint8_t)((((int32_t)(((int32_t)(((int32_t)(a0_out)))) & ((int32_t)(((int32_t)0x1ULL)))))) != 0)))
    {
      REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v2_x));
    }
    else
    {
      REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v2_x));
    }
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v3_y));
    REX_STORE_U32(((uint32_t)((a0_out) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v4_z));
  }
}
// Guest address 0x82F64690
extern "C" void sub_82F64690(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xAULL)) * 4u)))); return; }
  }
}
// Guest address 0x82F64698
extern "C" void sub_82F64698(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x82F65370
extern "C" void sub_82F65370(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ int32_t _c1 = a0_arg0; int32_t _c2 = ((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0x54ULL))))); ctx.r3.u64 = a0_arg0__raw; ctx.r4.s64 = (int64_t)_c2; ctx.lr = 0x82F6538Cu; sub_82F665F8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)(((((uint32_t)(a0_arg0)))) + 108u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)(((((uint32_t)(a0_arg0)))) + 112u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F6A5A8
extern "C" void sub_82F6A5A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v1_obj = ({ ctx.lr = 0x82F6A5C0u; sub_82FB4908(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    uint32_t v2_vt = ((uint32_t)REX_LOAD_U32(v1_obj));
    (void)(({ uint32_t _c1 = v1_obj; double _c2 = a0_f; uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_vt) + (uint32_t)(((int32_t)0x20ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.lr = 0x82F6A5D4u; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F6A7E8
extern "C" void sub_82F6A7E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  const uint64_t a0_p__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_p; int32_t _c2 = ((int32_t)0x0ULL); int32_t _c3 = ((int32_t)0x74ULL); ctx.r3.u64 = a0_p__raw; ctx.r4.s64 = (int64_t)_c2; ctx.r5.s64 = (int64_t)_c3; ctx.lr = 0x82F6A808u; sub_82DDB280(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x68ULL))))), sw_stfs(sw_lfs(REX_LOAD_U32(0x82000B34U))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F6B798
extern "C" void sub_82F6B798(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x82F6B7A0
extern "C" void sub_82F6B7A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82F6B7A8
extern "C" void sub_82F6B7A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82F6B7B0
extern "C" void sub_82F6B7B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82F6B7B8
extern "C" void sub_82F6B7B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xCULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x82F6B7C0
extern "C" void sub_82F6B7C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xCULL))))))); return; }
  }
}
// Guest address 0x82F6B7C8
extern "C" void sub_82F6B7C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 16u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x82F6B7D0
extern "C" void sub_82F6B7D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x4ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82F6B7D8
extern "C" void sub_82F6B7D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x5ULL)) * 4u)), sw_stfs(a1_f));
  }
}
// Guest address 0x82F6B7E0
extern "C" void sub_82F6B7E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x5ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82F6B7E8
extern "C" void sub_82F6B7E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    REX_STORE_U32(((uint32_t)((v2_self) + 24u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 0u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 28u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 32u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 8u))))));
  }
}
// Guest address 0x82F6B808
extern "C" void sub_82F6B808(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj1 = a1_arg1;
    uint32_t v3_obj0 = a0_arg0;
    double v4_value0 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj1) + 24u))));
    double v5_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj1) + 28u))));
    double v6_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj1) + 32u))));
    REX_STORE_U32(((uint32_t)((v3_obj0) + 0u)), sw_stfs(v4_value0));
    REX_STORE_U32(((uint32_t)((v3_obj0) + 4u)), sw_stfs(v5_value1));
    REX_STORE_U32(((uint32_t)((v3_obj0) + 8u)), sw_stfs(v6_value2));
  }
}
// Guest address 0x82F6F598
extern "C" void sub_82F6F598(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v1_self = a0_arg0;
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 0u)))); double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 8u)))); int32_t _c3 = ((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u)))); ctx.r3.s64 = (int64_t)_c1; ctx.f1.f64 = _c2; ctx.r5.s64 = (int64_t)_c3; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F6F048(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F700B8
extern "C" void sub_82F700B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ int32_t _c1 = ((int32_t)0x3ULL); uint32_t _c2 = ((uint32_t)(0x820811ECU)); uint32_t _c3 = ((uint32_t)(0x8208B480U)); ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.u64 = (uint64_t)_c3; ctx.lr = 0x82F700DCu; sub_82F35A40(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    { double _rv = sw_lfs(REX_LOAD_U32(0x82000B48U)); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F70A58
extern "C" void sub_82F70A58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v3_temp_r3;
    (void)((v3_temp_r3 = (uint32_t)(((uint32_t)(({ uint32_t _c1 = ((uint32_t)(fp + 80)); int32_t _c2 = ((int32_t)((uint32_t)((int32_t)(a0_arg0)) + (uint32_t)((int32_t)(((int32_t)0xC0ULL))))); int32_t _c3 = a1_arg1; ctx.r3.u64 = (uint64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.r5.u64 = a1_arg1__raw; ctx.lr = 0x82F70A7Cu; sub_82EB0BF8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_temp_r3) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_temp_r3) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_temp_r3) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F70AA8
extern "C" void sub_82F70AA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v3_ptr = ({ uint32_t _c1 = ((uint32_t)(fp + 80)); uint32_t _c2 = ((uint32_t)(((uint32_t)(((a0_arg0)) + 192u)))); uint32_t _c3 = a1_arg1; ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.u64 = a1_arg1__raw; ctx.lr = 0x82F70ACCu; sub_82F25F28(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; });
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F70C68
extern "C" void sub_82F70C68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  double a2_arg2 = ctx.f2.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v3_obj) + 48u)), sw_stfs(a1_arg1));
    REX_STORE_U32(((uint32_t)((v3_obj) + 52u)), sw_stfs(a2_arg2));
    (void)(({ uint32_t _c1 = v3_obj; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 0u))))) + (uint32_t)(((int32_t)0x77ULL)) * 4u)))); ctx.r3.u64 = (uint64_t)_c1; ctx.ctr.u64 = _f2; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F70C80
extern "C" void sub_82F70C80(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_self = a0_arg0;
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 48u))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_self) + 52u))))));
  }
}
// Guest address 0x82F70C98
extern "C" void sub_82F70C98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x3CULL))))))); return; }
  }
}
// Guest address 0x82F72AB0
extern "C" void sub_82F72AB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    double v2_value;
    double v3_value2;
    REX_STORE_U32(((uint32_t)((v1_self) + 0u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    (void)((v2_value = (sw_lfs(REX_LOAD_U32(0x82000B48U)))));
    (void)((v3_value2 = (sw_lfs(REX_LOAD_U32(0x82011EA0U)))));
    REX_STORE_U32(((uint32_t)((v1_self) + 4u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((v1_self) + 8u)), sw_stfs(v2_value));
    REX_STORE_U32(((uint32_t)((v1_self) + 12u)), sw_stfs(v3_value2));
  }
}
// Guest address 0x82F72B50
extern "C" void sub_82F72B50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    double v1_temp_f0;
    double v2_temp_f13;
    (void)((v1_temp_f0 = (sw_lfs(REX_LOAD_U32(0x82000B48U)))));
    (void)((v2_temp_f13 = (sw_lfs(REX_LOAD_U32(0x82000B34U)))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v1_temp_f0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v1_temp_f0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v2_temp_f13));
  }
}
// Guest address 0x82F72B90
extern "C" void sub_82F72B90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    double v1_temp_f0;
    (void)((v1_temp_f0 = (sw_rs(0x0.0p+0))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v1_temp_f0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v1_temp_f0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v1_temp_f0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(v1_temp_f0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x4ULL)) * 4u)), sw_stfs(v1_temp_f0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x5ULL)) * 4u)), sw_stfs(v1_temp_f0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x6ULL)) * 4u)), sw_stfs(v1_temp_f0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x7ULL)) * 4u)), sw_stfs(v1_temp_f0));
  }
}
// Guest address 0x82F735F8
extern "C" void sub_82F735F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  double a2_arg2 = ctx.f2.f64;
  double a3_arg3 = ctx.f3.f64;
  double a4_arg4 = ctx.f4.f64;
  double a5_arg5 = ctx.f5.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 68u)), sw_stfs(a1_arg1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 72u)), sw_stfs(a2_arg2));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 76u)), sw_stfs(a3_arg3));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 80u)), sw_stfs(a4_arg4));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 84u)), sw_stfs(a5_arg5));
  }
}
// Guest address 0x82F73610
extern "C" void sub_82F73610(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  double a2_arg2 = ctx.f2.f64;
  double a3_arg3 = ctx.f3.f64;
  double a4_arg4 = ctx.f4.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 88u)), sw_stfs(a1_arg1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 92u)), sw_stfs(a2_arg2));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 96u)), sw_stfs(a3_arg3));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 100u)), sw_stfs(a4_arg4));
  }
}
// Guest address 0x82F73738
extern "C" void sub_82F73738(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  uint32_t a4_arg4 = (uint32_t)ctx.r7.u64;
  uint32_t a5_arg5 = (uint32_t)ctx.r8.u64;
  {
    uint32_t v6_ptr = a0_arg0;
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v6_ptr) + 68u))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v6_ptr) + 72u))))));
    REX_STORE_U32(a3_arg3, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v6_ptr) + 76u))))));
    REX_STORE_U32(a4_arg4, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v6_ptr) + 80u))))));
    REX_STORE_U32(a5_arg5, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v6_ptr) + 84u))))));
  }
}
// Guest address 0x82F73768
extern "C" void sub_82F73768(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  uint32_t a4_arg4 = (uint32_t)ctx.r7.u64;
  {
    uint32_t v5_ptr = a0_arg0;
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr) + 88u))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr) + 92u))))));
    REX_STORE_U32(a3_arg3, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr) + 96u))))));
    REX_STORE_U32(a4_arg4, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr) + 100u))))));
  }
}
// Guest address 0x82F74848
extern "C" void sub_82F74848(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x34CULL))))))); return; }
  }
}
// Guest address 0x82F74850
extern "C" void sub_82F74850(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x34CULL))))), sw_stfs(a1_f));
    if (((uint8_t)!((sw_fgt(a1_f, sw_lfs(REX_LOAD_U32(0x82005254U)))))))
    {
      if (sw_flt(a1_f, sw_lfs(REX_LOAD_U32(0x82000B48U))))
      {
        (void)((a1_f = (sw_lfs(REX_LOAD_U32(0x82000B48U)))));
      }
    }
    else
    {
      (void)((a1_f = (sw_lfs(REX_LOAD_U32(0x82005254U)))));
    }
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL))))))); int32_t _c2 = ((int32_t)0xEULL); double _c3 = a1_f; ctx.r3.s64 = (int64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F6AE90(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F74888
extern "C" void sub_82F74888(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 848u)))); return; }
  }
}
// Guest address 0x82F74890
extern "C" void sub_82F74890(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x350ULL))))), sw_stfs(a1_v));
    if (sw_fgt(a1_v, sw_lfs(REX_LOAD_U32(0x82000B34U))))
    {
      (void)((a1_v = (sw_lfs(REX_LOAD_U32(0x82000B34U)))));
    }
    else
      if (sw_flt(a1_v, sw_lfs(REX_LOAD_U32(0x82000B3CU))))
      {
        (void)((a1_v = (sw_lfs(REX_LOAD_U32(0x82000B3CU)))));
      }
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL))))))); int32_t _c2 = ((int32_t)0xFULL); double _c3 = a1_v; ctx.r3.s64 = (int64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F6AE90(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F748C8
extern "C" void sub_82F748C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x354ULL))))))); return; }
  }
}
// Guest address 0x82F748D0
extern "C" void sub_82F748D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_obj) + 852u)), sw_stfs(a1_arg1));
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 8u)))); int32_t _c2 = ((int32_t)0x10ULL); ctx.r3.s64 = (int64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F6AE90(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F748E0
extern "C" void sub_82F748E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 856u)))); return; }
  }
}
// Guest address 0x82F748E8
extern "C" void sub_82F748E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x358ULL))))), sw_stfs(a1_v));
    if (sw_fgt(a1_v, sw_lfs(REX_LOAD_U32(0x82005254U))))
    {
      (void)((a1_v = (sw_lfs(REX_LOAD_U32(0x82005254U)))));
    }
    else
      if (sw_flt(a1_v, sw_lfs(REX_LOAD_U32(0x82000B48U))))
      {
        (void)((a1_v = (sw_lfs(REX_LOAD_U32(0x82000B48U)))));
      }
    (void)(({ uint32_t _c1 = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL))))))); int32_t _c2 = ((int32_t)0x11ULL); double _c3 = a1_v; ctx.r3.u64 = (uint64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F6AE90(ctx, base); ctx.fpscr.DisableFlushMode(); ctx.f1.f64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F74920
extern "C" void sub_82F74920(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x35CULL))))))); return; }
  }
}
// Guest address 0x82F74928
extern "C" void sub_82F74928(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x35CULL))))), sw_stfs(a1_v));
    if (((uint8_t)!sw_fgt(a1_v, sw_lfs(REX_LOAD_U32(0x82000B34U)))))
    {
      if (sw_flt(a1_v, sw_lfs(REX_LOAD_U32(0x82000B3CU))))
      {
        (void)((a1_v = (sw_lfs(REX_LOAD_U32(0x82000B3CU)))));
      }
    }
    else
    {
      (void)((a1_v = (sw_lfs(REX_LOAD_U32(0x82000B34U)))));
    }
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL))))))); int32_t _c2 = ((int32_t)0x12ULL); double _c3 = a1_v; ctx.r3.s64 = (int64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F6AE90(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F74960
extern "C" void sub_82F74960(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x360ULL)))))))); return; }
  }
}
// Guest address 0x82F74968
extern "C" void sub_82F74968(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_obj) + 864u)), sw_stfs(a1_arg1));
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 8u)))); int32_t _c2 = ((int32_t)0x13ULL); ctx.r3.s64 = (int64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F6AE90(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F74978
extern "C" void sub_82F74978(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x348ULL)))))))); return; }
  }
}
// Guest address 0x82F74980
extern "C" void sub_82F74980(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_obj) + 840u)), sw_stfs(a1_arg1));
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 8u)))); int32_t _c2 = ((int32_t)0x14ULL); ctx.r3.s64 = (int64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F6AE90(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F749C0
extern "C" void sub_82F749C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x324ULL))))))); return; }
  }
}
// Guest address 0x82F749C8
extern "C" void sub_82F749C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 808u)))); return; }
  }
}
// Guest address 0x82F749D0
extern "C" void sub_82F749D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 896u)))) / sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 888u)))))); return; }
  }
}
// Guest address 0x82F749E0
extern "C" void sub_82F749E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x32CULL))))))); return; }
  }
}
// Guest address 0x82F749E8
extern "C" void sub_82F749E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 900u)))) / sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 888u)))))); return; }
  }
}
// Guest address 0x82F749F8
extern "C" void sub_82F749F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 904u)))); return; }
  }
}
// Guest address 0x82F74A70
extern "C" void sub_82F74A70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x320ULL))))))); return; }
  }
}
// Guest address 0x82F74A88
extern "C" void sub_82F74A88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 820u)))); return; }
  }
}
// Guest address 0x82F74B50
extern "C" void sub_82F74B50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x390ULL))))))); return; }
  }
}
// Guest address 0x82F74F90
extern "C" void sub_82F74F90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    double v2_value0 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 828u))));
    double v3_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 832u))));
    double v4_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 836u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), sw_stfs(v2_value0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(v3_value1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(v4_value2));
  }
}
// Guest address 0x82F74FB0
extern "C" void sub_82F74FB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 828u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 832u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 836u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
}
// Guest address 0x82F7A500
extern "C" void sub_82F7A500(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82005210U)); return; }
  }
}
// Guest address 0x82F7D6D0
extern "C" void sub_82F7D6D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_ptr = (uint32_t)ctx.r3.u64;
  double a1_value = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_ptr) + (uint32_t)(((int32_t)0xA8ULL)) * 4u))), sw_stfs(a1_value));
  }
}
// Guest address 0x82F7D6E8
extern "C" void sub_82F7D6E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2A4ULL)))))))); return; }
  }
}
// Guest address 0x82F7D6F0
extern "C" void sub_82F7D6F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2E4ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x82F7D6F8
extern "C" void sub_82F7D6F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2E4ULL))))))); return; }
  }
}
// Guest address 0x82F7D718
extern "C" void sub_82F7D718(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ECULL)))))))); return; }
  }
}
// Guest address 0x82F7D720
extern "C" void sub_82F7D720(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 752u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x82F7D728
extern "C" void sub_82F7D728(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2F0ULL))))))); return; }
  }
}
// Guest address 0x82F7D788
extern "C" void sub_82F7D788(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    if (((uint8_t)((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 744u)))))) & ((uint32_t)(((uint32_t)(((int32_t)0x10ULL)))))))) != 0)))
    {
      REX_STORE_U32(((uint32_t)((v2_self) + 540u)), sw_stfs(a1_arg1));
      REX_STORE_U32(((uint32_t)((v2_self) + 440u)), sw_stfs(a1_arg1));
    }
  }
}
// Guest address 0x82F7D7C8
extern "C" void sub_82F7D7C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    uint32_t v3_ptr = a1_arg1;
    REX_STORE_U32(((uint32_t)((v2_self) + 696u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 700u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 8u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 704u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 12u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 708u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 16u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 712u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 20u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 0u)), (uint32_t)(uint32_t)(0x8216EBC4U));
  }
}
// Guest address 0x82F7D838
extern "C" void sub_82F7D838(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj0 = a0_arg0;
    uint32_t v3_obj1 = a1_arg1;
    REX_STORE_U32(((uint32_t)((v2_obj0) + 720u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 4u))))));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 724u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 8u))))));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 728u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 12u))))));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 732u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 16u))))));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 736u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 20u))))));
    REX_STORE_U32(((uint32_t)((v3_obj1) + 0u)), (uint32_t)(uint32_t)(((uint32_t)(0x8216EBC4U))));
  }
}
// Guest address 0x82F7D870
extern "C" void sub_82F7D870(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_obj0 = a0_arg0;
    uint32_t v3_obj1 = a1_arg1;
    double v4_value0 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 720u))));
    double v5_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 724u))));
    double v6_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 728u))));
    double v7_value3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 732u))));
    double v8_value4 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj1) + 736u))));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 0u)), (uint32_t)(uint32_t)(((uint32_t)(0x8216EBC4U))));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 4u)), sw_stfs(v4_value0));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 8u)), sw_stfs(v5_value1));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 12u)), sw_stfs(v6_value2));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 16u)), sw_stfs(v7_value3));
    REX_STORE_U32(((uint32_t)((v2_obj0) + 20u)), sw_stfs(v8_value4));
  }
}
// Guest address 0x82F84CB8
extern "C" void sub_82F84CB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x170ULL))))))); return; }
  }
}
// Guest address 0x82F84CC0
extern "C" void sub_82F84CC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x174ULL)))))))); return; }
  }
}
// Guest address 0x82F84CC8
extern "C" void sub_82F84CC8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x178ULL))))))); return; }
  }
}
// Guest address 0x82F86020
extern "C" void sub_82F86020(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 364u))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 156u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 160u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 164u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 168u))))));
  }
}
// Guest address 0x82F89098
extern "C" void sub_82F89098(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 364u))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 136u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 140u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 144u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 148u))))));
  }
}
// Guest address 0x82F8A790
extern "C" void sub_82F8A790(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    REX_STORE_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x16CULL))))), sw_stfs(a1_f));
    (void)(({ ctx.lr = 0x82F8A7B4u; sub_82F474C0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    (void)(({ int32_t _c1 = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xBCULL))))))); int32_t _c2 = ((int32_t)0x0ULL); double _c3 = a1_f; ctx.r3.s64 = (int64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.lr = 0x82F8A7C4u; sub_82FC3B00(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F8AF58
extern "C" void sub_82F8AF58(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 144u;  // original frame: stwu r1,-144(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 144u;  // r1 inside the body; frame objects live at fp+off
  {
    uint32_t v2_ptr = a0_arg0;
    (void)(({ uint32_t _c1 = a0_arg0; uint32_t _c2 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82F8AF7Cu; sub_82EB10F0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + 24u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 364u))))));
    (void)(({ uint32_t _c3 = a1_arg1; uint32_t _c4 = ((uint32_t)(((uint32_t)(fp + 80)))); ctx.r3.u64 = a1_arg1__raw; ctx.r4.u64 = (uint64_t)_c4; ctx.lr = 0x82F8AF90u; sub_82FAA8F0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F8B2D8
extern "C" void sub_82F8B2D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x16CULL)))))))); return; }
  }
}
// Guest address 0x82F8B2E0
extern "C" void sub_82F8B2E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 368u)))) * sw_lfs(REX_LOAD_U32(0x82000C18U)))); return; }
  }
}
// Guest address 0x82F8B300
extern "C" void sub_82F8B300(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_value = a1_arg1;
    (void)(({ ctx.lr = 0x82F8B320u; sub_82EB10F0(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)((v3_value) + 24u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr) + 364u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F8CBF0
extern "C" void sub_82F8CBF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a1_out) + 8u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((a1_out) + 4u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((a1_out) + 0u)), sw_stfs(sw_rs(0x0.0p+0)));
    REX_STORE_U32(((uint32_t)((a1_out) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a0_self) + 364u))) + 0u))))));
  }
}
// Guest address 0x82F8D470
extern "C" void sub_82F8D470(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_unused = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  {
    double v2_a = sw_rs(0x0.0p+0);
    double v3_b = sw_rs(0x1.fffffe0000000p+127);
    REX_STORE_U32(((uint32_t)((a1_out) + 8u)), sw_stfs(v2_a));
    REX_STORE_U32(((uint32_t)((a1_out) + 4u)), sw_stfs(v2_a));
    REX_STORE_U32(((uint32_t)((a1_out) + 0u)), sw_stfs(v2_a));
    REX_STORE_U32(((uint32_t)((a1_out) + 12u)), sw_stfs(v3_b));
  }
}
// Guest address 0x82F8D498
extern "C" void sub_82F8D498(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_unused = (uint32_t)ctx.r3.u64;
  uint32_t a1_out = (uint32_t)ctx.r4.u64;
  {
    double v2_a = sw_rs(0x0.0p+0);
    double v3_b = sw_rs(0x1.fffffe0000000p+127);
    REX_STORE_U32(((uint32_t)((a1_out) + 8u)), sw_stfs(v2_a));
    REX_STORE_U32(((uint32_t)((a1_out) + 4u)), sw_stfs(v2_a));
    REX_STORE_U32(((uint32_t)((a1_out) + 0u)), sw_stfs(v2_a));
    REX_STORE_U32(((uint32_t)((a1_out) + 12u)), sw_stfs(v3_b));
  }
}
// Guest address 0x82F8DCA8
extern "C" void sub_82F8DCA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_out = (uint32_t)ctx.r3.u64;
  uint32_t a1_self = (uint32_t)ctx.r4.u64;
  {
    double v2_x = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_self) + 364u))) + 0u))));
    double v3_y = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_self) + 364u))) + 4u))));
    double v4_z = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_self) + 364u))) + 8u))));
    double v5_w = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((a1_self) + 364u))) + 12u))));
    REX_STORE_U32(((uint32_t)((a0_out) + 0u)), sw_stfs(v2_x));
    REX_STORE_U32(((uint32_t)((a0_out) + 4u)), sw_stfs(v3_y));
    REX_STORE_U32(((uint32_t)((a0_out) + 8u)), sw_stfs(v4_z));
    REX_STORE_U32(((uint32_t)((a0_out) + 12u)), sw_stfs(v5_w));
  }
}
// Guest address 0x82F94880
extern "C" void sub_82F94880(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x82F94898u; sub_82F70CA0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x170ULL))))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c2 = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x170ULL))))))); int32_t _c3 = ((int32_t)0x12ULL); double _c4 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.r4.s64 = (int64_t)_c3; ctx.f1.f64 = _c4; ctx.lr = 0x82F948B0u; sub_82F69B80(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F95E28
extern "C" void sub_82F95E28(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x82F95E40u; sub_82F70CA0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x19CULL))))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c2 = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x19CULL))))))); int32_t _c3 = ((int32_t)0x12ULL); double _c4 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.r4.s64 = (int64_t)_c3; ctx.f1.f64 = _c4; ctx.lr = 0x82F95E58u; sub_82F69B80(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F973A8
extern "C" void sub_82F973A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_obj = a0_arg0;
    uint32_t v3_target = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 0u))));
    REX_STORE_U32(((uint32_t)((v2_obj) + 408u)), sw_stfs(a1_farg0));
    (void)(({ uint32_t _f1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)((v3_target) + 476u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))); ctx.ctr.u64 = _f1; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f1); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F97DC0
extern "C" void sub_82F97DC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x130ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x82F97DC8
extern "C" void sub_82F97DC8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x134ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x82F97DF8
extern "C" void sub_82F97DF8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x130ULL)))))))); return; }
  }
}
// Guest address 0x82F97E00
extern "C" void sub_82F97E00(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x134ULL))))))); return; }
  }
}
// Guest address 0x82F98D30
extern "C" void sub_82F98D30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 328u)), sw_stfs(a1_farg0));
    (void)(({ uint32_t _f1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 0u))))) + (uint32_t)(((int32_t)0x77ULL)) * 4u)))); ctx.ctr.u64 = _f1; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f1); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F98D48
extern "C" void sub_82F98D48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 332u)), sw_stfs(a1_arg1));
    (void)(({ uint32_t _f1 = ((uint32_t)REX_LOAD_U32(((uint32_t)(((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 0u)))))) + 476u)))); ctx.ctr.u64 = _f1; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f1); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F98DA8
extern "C" void sub_82F98DA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x148ULL))))))); return; }
  }
}
// Guest address 0x82F98DB0
extern "C" void sub_82F98DB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x14CULL)))))))); return; }
  }
}
// Guest address 0x82F98DB8
extern "C" void sub_82F98DB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 336u)))); return; }
  }
}
// Guest address 0x82F99190
extern "C" void sub_82F99190(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ uint32_t _c1 = a0_a; ctx.r3.u64 = a0_a__raw; ctx.lr = 0x82F991A8u; sub_82F70CA0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    if (((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x280ULL))))))))) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
    {
      (void)(({ uint32_t _c2 = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x280ULL))))))); int32_t _c3 = ((int32_t)0x12ULL); double _c4 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3CULL))))))); ctx.r3.u64 = (uint64_t)_c2; ctx.r4.s64 = (int64_t)_c3; ctx.f1.f64 = _c4; ctx.lr = 0x82F991C0u; sub_82F69B80(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F99B88
extern "C" void sub_82F99B88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_x = ctx.f1.f64;
  uint32_t a1_r4 = (uint32_t)ctx.r4.u64;
  uint32_t a2_r5 = (uint32_t)ctx.r5.u64;
  {
    double v3_x2 = sw_rs((a0_x * a0_x));
    double v4_d = sw_rs((v3_x2 + sw_rs(0x1.0000000000000p+0)));
    double v5_inv = sw_rs((sw_rs(0x1.0000000000000p+0) / v4_d));
    double v6_s = sw_rs((v5_inv * a0_x));
    double v7_c = sw_rs(((sw_rs((sw_rs(0x1.0000000000000p+0) - v3_x2))) * v5_inv));
    REX_STORE_U32(a1_r4, sw_stfs(sw_rs((v6_s * sw_rs(0x1.0000000000000p+1)))));
    REX_STORE_U32(a2_r5, sw_stfs(v7_c));
  }
}
// Guest address 0x82F99BC0
extern "C" void sub_82F99BC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_arg0 = ctx.f1.f64;
  double a1_arg1 = ctx.f2.f64;
  {
    double v2_temp_f13;
    (void)((v2_temp_f13 = ((sw_rs(-std::fma(a0_arg0, a1_arg1, -(sw_lfs(REX_LOAD_U32(0x82000B34U)))))))));
    if (sw_fne(v2_temp_f13, sw_lfs(REX_LOAD_U32(0x82000B48U))))
    {
      { ctx.f1.f64 = (sw_rs(((sw_rs((a0_arg0 + a1_arg1))) / v2_temp_f13))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B48U)); return; }
  }
}
// Guest address 0x82F9C4D8
extern "C" void sub_82F9C4D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 504u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 508u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 512u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 516u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 520u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 524u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 528u))))));
  }
}
// Guest address 0x82F9C518
extern "C" void sub_82F9C518(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_ptr = a0_arg0;
    uint32_t v4_value0 = a1_arg1;
    uint32_t v5_value1 = a2_arg2;
    REX_STORE_U32(((uint32_t)((v4_value0) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 532u))))));
    REX_STORE_U32(((uint32_t)((v4_value0) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 536u))))));
    REX_STORE_U32(((uint32_t)((v4_value0) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 540u))))));
    REX_STORE_U32(((uint32_t)((v5_value1) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 544u))))));
    REX_STORE_U32(((uint32_t)((v5_value1) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 548u))))));
    REX_STORE_U32(((uint32_t)((v5_value1) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 552u))))));
  }
}
// Guest address 0x82F9C550
extern "C" void sub_82F9C550(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  double a2_farg1 = ctx.f2.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 556u)), sw_stfs(a1_farg0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 560u)), sw_stfs(a2_farg1));
  }
}
// Guest address 0x82F9C560
extern "C" void sub_82F9C560(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 556u))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 560u))))));
  }
}
// Guest address 0x82F9C578
extern "C" void sub_82F9C578(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 564u)))); return; }
  }
}
// Guest address 0x82F9C6D8
extern "C" void sub_82F9C6D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 456u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 460u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 464u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 468u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 12u))))));
    (void)(({ uint32_t _c1 = a0_arg0; uint32_t _f2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 0u))))) + (uint32_t)(((int32_t)0x77ULL)) * 4u)))); ctx.r3.u64 = a0_arg0__raw; ctx.ctr.u64 = _f2; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f2); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F9C8F8
extern "C" void sub_82F9C8F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v2_p = ((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x280ULL)))))));
    REX_STORE_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x234ULL))))), sw_stfs(a1_f));
    if (((uint8_t)(((uint32_t)(v2_p)) != ((uint32_t)(((uint32_t)(((int32_t)0x0ULL))))))))
      (void)(({ uint32_t _c1 = v2_p; int32_t _c2 = ((int32_t)0xBULL); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.s64 = (int64_t)_c2; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82F69B80(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82F9C948
extern "C" void sub_82F9C948(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    int32_t v2_value0 = ((int32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 456u))));
    double v3_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 460u))));
    double v4_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 464u))));
    double v5_value3 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 468u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(v3_value1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(v4_value2));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), sw_stfs(v5_value3));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), (uint32_t)(int32_t)(v2_value0));
  }
}
// Guest address 0x82F9C970
extern "C" void sub_82F9C970(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_ptr1 = a1_arg1;
    int32_t v4_value = ((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr1) + 472u))));
    double v5_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr1) + 476u))));
    double v6_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr1) + 480u))));
    double v7_value3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr1) + 484u))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 4u)), sw_stfs(v5_value1));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 8u)), sw_stfs(v6_value2));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 12u)), sw_stfs(v7_value3));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 0u)), (uint32_t)(int32_t)(v4_value));
  }
}
// Guest address 0x82F9C998
extern "C" void sub_82F9C998(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    int32_t v2_value0 = ((int32_t)REX_LOAD_U32(((uint32_t)((a1_arg1) + 488u))));
    double v3_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 492u))));
    double v4_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 496u))));
    double v5_value3 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 500u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(v3_value1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(v4_value2));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), sw_stfs(v5_value3));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), (uint32_t)(int32_t)(v2_value0));
  }
}
// Guest address 0x82FC2710
extern "C" void sub_82FC2710(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  double a0_a = ctx.f1.f64;
  double a1_b = ctx.f2.f64;
  uint32_t a2_mode = (uint32_t)ctx.r5.u64;
  {
    switch (a2_mode)
    {
      case 0LL:
        { ctx.f1.f64 = sw_rs(((sw_rs((a0_a + a1_b))) * sw_lfs(REX_LOAD_U32(0x82000AE4U)))); return; }
      case 1LL:
        { ctx.f1.f64 = sw_rs(sw_fsel(sw_rs((a0_a - a1_b)), a1_b, a0_a)); return; }
      case 2LL:
        { ctx.f1.f64 = sw_rs((a0_a * a1_b)); return; }
      default:
        { ctx.f1.f64 = sw_rs(sw_fsel(sw_rs((a0_a - a1_b)), a0_a, a1_b)); return; }
    }
  }
}
// Guest address 0x82FC4C10
extern "C" void sub_82FC4C10(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    (void)(({ int32_t _c1 = ((int32_t)0x3ULL); uint32_t _c2 = ((uint32_t)(0x820811ECU)); uint32_t _c3 = ((uint32_t)(0x8208FE58U)); ctx.r3.s64 = (int64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.r5.u64 = (uint64_t)_c3; ctx.lr = 0x82FC4C34u; sub_82F35A40(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    { double _rv = sw_lfs(REX_LOAD_U32(0x82000B48U)); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.f1.f64 = _rv; return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82FC57B0
extern "C" void sub_82FC57B0(PPCContext& __restrict ctx, uint8_t* base) {
  PPCVRegister a0_v = ctx.v1;
  uint32_t a1_base = (uint32_t)ctx.r3.u64;
  int32_t a2_off = (int32_t)ctx.r4.u64;
  {
    sw_stvx(base, (((uint32_t)((a1_base) + (uint32_t)(a2_off)))), a0_v);
  }
}
// Guest address 0x82FC5BB0
extern "C" void sub_82FC5BB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1FULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FC5BB8
extern "C" void sub_82FC5BB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1FULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82FC7740
extern "C" void sub_82FC7740(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_src = (uint32_t)ctx.r4.u64;
  uint32_t a2_index = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_obj = a0_arg0;
    uint32_t v4_base = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 512u))));
    int32_t v5_count = sw_shrs32((int32_t)((((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 480u)))))) - (uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 476u)))))))))), (uint32_t)(((int32_t)0x4ULL)));
    if (((uint8_t)(((uint32_t)(a2_index)) < ((uint32_t)(((uint32_t)(v5_count)))))))
    {
      int32_t v6_value = ((int32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 660u))))) + (uint32_t)(a2_index) * 4u))));
      uint32_t v7_ptr = (((uint32_t)((v4_base) + (uint32_t)(((int32_t)((uint32_t)((int32_t)((((int32_t)((uint32_t)((int32_t)(v6_value)) + (uint32_t)((int32_t)((sw_shls32((int32_t)(v6_value), (uint32_t)(((int32_t)0x1ULL))))))))))) * (uint32_t)((int32_t)(((int32_t)0x4ULL)))))))));
      REX_STORE_U32(((uint32_t)((v7_ptr) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
      REX_STORE_U32(((uint32_t)((v7_ptr) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
      REX_STORE_U32(((uint32_t)((v7_ptr) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_src) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    }
  }
}
// Guest address 0x82FCA8A0
extern "C" void sub_82FCA8A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_ptr = a0_arg0;
    uint32_t v4_src = ((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 476u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x4ULL)))))) * 4u));
    uint32_t v5_dst = ((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 488u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x4ULL)))))) * 4u));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_src) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_src) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_src) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_dst) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x4ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_dst) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x5ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v5_dst) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
}
// Guest address 0x82FCA8E8
extern "C" void sub_82FCA8E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_base = ((uint32_t)REX_LOAD_U32(((uint32_t)(((a0_arg0)) + 488u))));
    uint32_t v4_entry = (((uint32_t)((v3_base) + (uint32_t)((sw_shls32((int32_t)(a1_arg1), (uint32_t)(((int32_t)0x4ULL))))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_entry) + 0u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_entry) + 4u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_entry) + 8u))))));
  }
}
// Guest address 0x82FCA910
extern "C" void sub_82FCA910(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  const uint64_t a0_self__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v3_obj = a0_self;
    uint32_t v4_dest = ((uint32_t)((((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 488u)))))) + (uint32_t)((int32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x10ULL))))))))))));
    REX_STORE_U32(((uint32_t)((v4_dest) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v4_dest) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v4_dest) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    (void)(({ uint32_t _c1 = a0_self; double _c2 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_obj) + 128u)))); uint32_t _f3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 0u))))) + (uint32_t)(sw_divs32((int32_t)(((int32_t)0x174ULL)), (int32_t)(((int32_t)0x4ULL)))) * 4u)))); ctx.r3.u64 = a0_self__raw; ctx.f1.f64 = _c2; ctx.ctr.u64 = _f3; ctx.r1.u64 = sp0; ctx.lr = lr0; REX_CALL_INDIRECT_FUNC(_f3); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82FCA948
extern "C" void sub_82FCA948(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 476u))))) + (uint32_t)(a1_arg1) * 16u))) + 12u)))); return; }
  }
}
// Guest address 0x82FD1000
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82FD1000(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82FD1000(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  const uint64_t a0_a__raw = ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  const uint64_t a1_b__raw = ctx.r4.u64;
  uint32_t a2_unnamed = (uint32_t)ctx.r5.u64;
  uint32_t a3_d = (uint32_t)ctx.r6.u64;
  const uint64_t a3_d__raw = ctx.r6.u64;
  int32_t a4_e = (int32_t)ctx.r7.u64;
  const uint64_t a4_e__raw = ctx.r7.u64;
  uint32_t a5_f = (uint32_t)ctx.r8.u64;
  const uint64_t a5_f__raw = ctx.r8.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    double v6_z = sw_rs(0x0.0p+0);
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v6_z));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v6_z));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v6_z));
    (void)(({ uint32_t _c1 = a0_a; uint32_t _c2 = a1_b; uint32_t _c3 = ((uint32_t)(fp + 80)); uint32_t _c4 = a3_d; int32_t _c5 = ((int32_t)0x1ULL); uint32_t _c6 = a5_f; int32_t _c7 = a4_e; ctx.r3.u64 = a0_a__raw; ctx.r4.u64 = a1_b__raw; ctx.r5.u64 = (uint64_t)_c3; ctx.r6.u64 = a3_d__raw; ctx.r7.s64 = (int64_t)_c5; ctx.r8.u64 = a5_f__raw; ctx.r9.u64 = a4_e__raw; ctx.lr = 0x82FD1030u; sub_82FD0A40(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82FD2CB0
extern "C" void sub_82FD2CB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    if (((uint8_t)((((uint8_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 872u)))))) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))) && (((uint8_t)(((uint32_t)((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 8u)))))) & ((uint32_t)(((uint32_t)(((int32_t)0x4ULL)))))))))) == ((uint32_t)(((uint32_t)(((int32_t)0x0ULL)))))))))))
    {
      double v1_value = sw_lfs(REX_LOAD_U32(0x82000B48U));
      REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v1_value));
      REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v1_value));
      REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v1_value));
      (void)(({ uint32_t _c1 = a0_arg0; uint32_t _c2 = ((uint32_t)(fp + 80)); ctx.r3.u64 = a0_arg0__raw; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x82FD2CF4u; sub_82FD2020(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82FE01D0
extern "C" void sub_82FE01D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xCULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x82FE01D8
extern "C" void sub_82FE01D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xCULL))))))); return; }
  }
}
// Guest address 0x82FE01E0
extern "C" void sub_82FE01E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x12ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82FE01E8
extern "C" void sub_82FE01E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x48ULL))))))); return; }
  }
}
// Guest address 0x82FE01F0
extern "C" void sub_82FE01F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_obj) + 16u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x82FE01F8
extern "C" void sub_82FE01F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x4ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE0200
extern "C" void sub_82FE0200(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x5ULL)) * 4u)), sw_stfs(a1_f));
  }
}
// Guest address 0x82FE0208
extern "C" void sub_82FE0208(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x5ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE0210
extern "C" void sub_82FE0210(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xAULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82FE0218
extern "C" void sub_82FE0218(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xAULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE0220
extern "C" void sub_82FE0220(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x40ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x82FE0228
extern "C" void sub_82FE0228(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x10ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE0230
extern "C" void sub_82FE0230(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x11ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82FE0238
extern "C" void sub_82FE0238(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x11ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE0240
extern "C" void sub_82FE0240(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x9ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82FE0248
extern "C" void sub_82FE0248(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x9ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE0290
extern "C" void sub_82FE0290(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 100u)))) * sw_lfs(REX_LOAD_U32(0x82000C18U)))); return; }
  }
}
// Guest address 0x82FE02A8
extern "C" void sub_82FE02A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    if (((uint8_t)!((sw_flt(a1_arg1, sw_lfs(REX_LOAD_U32(0x82000B48U)))))))
    {
      REX_STORE_U32(((uint32_t)((a0_arg0) + 104u)), sw_stfs(a1_arg1));
    }
  }
}
// Guest address 0x82FE02C0
extern "C" void sub_82FE02C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1AULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE02C8
extern "C" void sub_82FE02C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1BULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE02D0
extern "C" void sub_82FE02D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2B4ULL))))))); return; }
  }
}
// Guest address 0x82FE02D8
extern "C" void sub_82FE02D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_value = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x6ULL)) * 4u)), sw_stfs(a1_value));
  }
}
// Guest address 0x82FE02E0
extern "C" void sub_82FE02E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x6ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE02E8
extern "C" void sub_82FE02E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x7ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82FE02F0
extern "C" void sub_82FE02F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x7ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE02F8
extern "C" void sub_82FE02F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_b = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x8ULL)) * 4u)), sw_stfs(a1_b));
  }
}
// Guest address 0x82FE0300
extern "C" void sub_82FE0300(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FE0308
extern "C" void sub_82FE0308(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xCULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82FE0310
extern "C" void sub_82FE0310(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x30ULL))))))); return; }
  }
}
// Guest address 0x82FE0318
extern "C" void sub_82FE0318(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xBULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82FE0320
extern "C" void sub_82FE0320(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x82FE0340
extern "C" void sub_82FE0340(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(0x82000B34U)) - sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 52u)))))); return; }
  }
}
// Guest address 0x82FE0370
extern "C" void sub_82FE0370(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_rs((sw_lfs(REX_LOAD_U32(0x82000B34U)) - sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 56u)))))); return; }
  }
}
// Guest address 0x82FE0390
extern "C" void sub_82FE0390(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x3CULL))))))); return; }
  }
}
// Guest address 0x82FE0398
extern "C" void sub_82FE0398(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 76u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 80u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 84u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
}
// Guest address 0x82FE03D8
extern "C" void sub_82FE03D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 88u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 92u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 96u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
}
// Guest address 0x82FE3878
extern "C" void sub_82FE3878(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    if (sw_fgt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    if (sw_fgt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    if (sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    if (sw_flt(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x3ULL)) * 4u)))), sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x3ULL)) * 4u))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
  }
}
// Guest address 0x82FE3C00
extern "C" void sub_82FE3C00(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  int32_t a2_arg2 = (int32_t)ctx.r5.u64;
  const uint64_t a2_arg2__raw = ctx.r5.u64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  const uint64_t a3_arg3__raw = ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    uint32_t v4_self = a0_arg0;
    (void)(({ int32_t _c1 = a1_arg1; int32_t _c2 = ((int32_t)(((uint32_t)(((uint32_t)((v4_self) + 16u)))))); double _c3 = sw_lfs(REX_LOAD_U32(((uint32_t)((v4_self) + 24u)))); int32_t _c4 = a2_arg2; int32_t _c5 = a3_arg3; ctx.r3.u64 = a1_arg1__raw; ctx.r4.s64 = (int64_t)_c2; ctx.f1.f64 = _c3; ctx.r6.u64 = a2_arg2__raw; ctx.r7.u64 = a3_arg3__raw; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82FE3A78(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82FE4220
extern "C" void sub_82FE4220(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  int32_t a2_i = (int32_t)ctx.r5.u64;
  {
    double v3_y = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(a2_i) * 4u)))) - sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    double v4_x = sw_rs((sw_lfs(REX_LOAD_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x0ULL)) * 4u)))) - sw_lfs(REX_LOAD_U32(((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    { ctx.f1.f64 = sw_rs(std::fma(v4_x, v4_x, (sw_rs((v3_y * v3_y))))); return; }
  }
}
// Guest address 0x82FE5CD0
extern "C" void sub_82FE5CD0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    double v1_value = sw_rs(0x0.0p+0);
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_obj) + 20u)), sw_stfs(v1_value));
    REX_STORE_U32(((uint32_t)((v2_obj) + 16u)), sw_stfs(v1_value));
    REX_STORE_U32(((uint32_t)((v2_obj) + 36u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v2_obj) + 24u)), sw_stfs(v1_value));
    REX_STORE_U32(((uint32_t)((v2_obj) + 40u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
    REX_STORE_U32(((uint32_t)((v2_obj) + 44u)), (uint32_t)(int32_t)(((int32_t)0x0ULL)));
  }
}
// Guest address 0x82FE7980
extern "C" void sub_82FE7980(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t a1_arg1__raw = ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    if (((uint8_t)(((uint32_t)(a1_arg1)) != ((uint32_t)(((uint32_t)0x0ULL))))))
    {
      (void)(({ uint32_t _c1 = a1_arg1; double _c2 = sw_lfs(REX_LOAD_U32(0x82000C18U)); ctx.r3.u64 = a1_arg1__raw; ctx.f1.f64 = _c2; ctx.lr = 0x82FE79A4u; sub_82FEA9C8(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
    }
    { int32_t _rv = ((int32_t)0x1ULL); ctx.r1.u64 = sp0; ctx.lr = lr0; { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(_rv); return; } }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82FEE230
extern "C" void sub_82FEE230(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 16u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 20u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
  }
}
// Guest address 0x82FEE250
extern "C" void sub_82FEE250(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    double v2_value0 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 12u))));
    double v3_value1 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 16u))));
    double v4_value2 = sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 20u))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), sw_stfs(v2_value0));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), sw_stfs(v3_value1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(v4_value2));
  }
}
// Guest address 0x82FEE270
extern "C" void sub_82FEE270(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x28ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FEE278
extern "C" void sub_82FEE278(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 164u)))); return; }
  }
}
// Guest address 0x82FEE280
extern "C" void sub_82FEE280(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xB8ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x82FEE288
extern "C" void sub_82FEE288(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xB8ULL))))))); return; }
  }
}
// Guest address 0x82FEE290
extern "C" void sub_82FEE290(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x82FEE298
extern "C" void sub_82FEE298(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u)))); return; }
  }
}
// Guest address 0x82FEE2A0
extern "C" void sub_82FEE2A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xB4ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x82FEE2A8
extern "C" void sub_82FEE2A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xB4ULL))))))); return; }
  }
}
// Guest address 0x82FEE2B0
extern "C" void sub_82FEE2B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_ptr = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_ptr) + 188u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x82FEE2B8
extern "C" void sub_82FEE2B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xBCULL))))))); return; }
  }
}
// Guest address 0x82FEE310
extern "C" void sub_82FEE310(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 148u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 152u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 156u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
    (void)(({ ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82FED910(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x82FEE648
extern "C" void sub_82FEE648(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  {
    REX_STORE_U8(((uint32_t)((a1_arg1) + 24u)), (uint8_t)(int8_t)(((int8_t)(((int32_t)0x1ULL)))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 0u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + 0u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + 4u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 8u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + 8u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a3_arg3) + 0u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 16u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a3_arg3) + 4u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + 20u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a3_arg3) + 8u))))));
  }
}
// Guest address 0x82FF56F0
extern "C" void sub_82FF56F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 56u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_inner) + 224u)))); return; }
  }
}
// Guest address 0x82FF5700
extern "C" void sub_82FF5700(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_obj = a0_arg0;
    uint32_t v3_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_obj) + 56u))));
    REX_STORE_U32(((uint32_t)((v3_inner) + 224u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x82FF94E0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_82FF94E0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_82FF94E0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  uint32_t a3_arg3 = (uint32_t)ctx.r6.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v4_obj = a0_arg0;
    REX_STORE_U8(a2_arg2, (uint8_t)(uint8_t)(((uint8_t)(((int32_t)0x0ULL)))));
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v4_obj) + 28u)))))) == ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint8_t v5_ok = ({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x82FF9510u; sub_82FF91F8(ctx, base); ctx.fpscr.DisableFlushMode(); (uint8_t)ctx.r3.u64; });
      if (((uint8_t)(((int32_t)(((int32_t)(v5_ok)))) != ((int32_t)(((int32_t)0x0ULL))))))
      {
        REX_STORE_U32(((uint32_t)((v4_obj) + 28u)), (uint32_t)(int32_t)(((int32_t)0xAULL)));
        REX_STORE_U8(a2_arg2, (uint8_t)(uint8_t)(((uint8_t)(((int32_t)0x1ULL)))));
        REX_STORE_U32(((uint32_t)((a3_arg3) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_obj) + 16u))))));
        REX_STORE_U32(((uint32_t)((a3_arg3) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_obj) + 20u))))));
        REX_STORE_U32(((uint32_t)((a3_arg3) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_obj) + 24u))))));
      }
    }
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v4_obj) + 28u)))))) > ((int32_t)(((int32_t)0x0ULL))))))
    {
      REX_STORE_U32(((uint32_t)((v4_obj) + 28u)), (uint32_t)(int32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v4_obj) + 28u)))))) - (uint32_t)((int32_t)(((int32_t)0x1ULL)))))));
    }
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x83002668
extern "C" void sub_83002668(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  double a2_arg2 = ctx.f1.f64;
  int32_t a3_arg3 = (int32_t)ctx.r6.u64;
  int32_t a4_arg4 = (int32_t)ctx.r7.u64;
  double a5_arg5 = ctx.f2.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 8u)), sw_stfs(a2_arg2));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 20u)), sw_stfs(a5_arg5));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 4u)), (uint32_t)(int32_t)(a1_arg1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 12u)), (uint32_t)(int32_t)(a3_arg3));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 16u)), (uint32_t)(int32_t)(a4_arg4));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 0u)), (uint32_t)(uint32_t)(0x820916D8U));
  }
}
// Guest address 0x830086E0
extern "C" void sub_830086E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  int32_t a1_a = (int32_t)ctx.r4.u64;
  double a2_b = ctx.f1.f64;
  double a3_c = ctx.f2.f64;
  int32_t a4_d = (int32_t)ctx.r7.u64;
  PPCVRegister a5_v = ctx.v1;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + 0u)), (uint32_t)(uint32_t)(((uint32_t)(0x82091800U))));
    REX_STORE_U32(((uint32_t)((a0_p) + 4u)), (uint32_t)(int32_t)(a1_a));
    REX_STORE_U32(((uint32_t)((a0_p) + 8u)), sw_stfs(a2_b));
    REX_STORE_U32(((uint32_t)((a0_p) + 12u)), sw_stfs(a3_c));
    sw_stvx(base, ((uint32_t)((a0_p) + 16u)), a5_v);
    REX_STORE_U8(((uint32_t)((a0_p) + 32u)), (uint8_t)(uint8_t)(((uint8_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((a0_p) + 36u)), (uint32_t)(int32_t)(a4_d));
    { ctx.r3.u64 = (uint64_t)(uint32_t)(uint32_t)(a0_p); return; }
  }
}
// Guest address 0x830110A8
extern "C" void sub_830110A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83011108
extern "C" void sub_83011108(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 28u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_inner) + 8u)))); return; }
  }
}
// Guest address 0x83011118
extern "C" void sub_83011118(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 28u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_inner) + 12u)))); return; }
  }
}
// Guest address 0x83011128
extern "C" void sub_83011128(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 28u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_inner) + 4u)))); return; }
  }
}
// Guest address 0x83011138
extern "C" void sub_83011138(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 28u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_inner) + 52u)))); return; }
  }
}
// Guest address 0x83011148
extern "C" void sub_83011148(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    uint32_t v2_inner = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 28u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_inner) + 56u)))); return; }
  }
}
// Guest address 0x83011178
extern "C" void sub_83011178(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 28u))))) + 60u)))); return; }
  }
}
// Guest address 0x830113B8
extern "C" void sub_830113B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_self = ((uint32_t)(a0_arg0));
    REX_STORE_U32(((uint32_t)((v2_self) + 32u)), sw_stfs(a1_arg1));
    (void)(({ ctx.lr = 0x830113D4u; sub_83011240(ctx, base); ctx.fpscr.DisableFlushMode(); (uint32_t)ctx.r3.u64; }));
    REX_STORE_U32(((uint32_t)((v2_self) + 12u)), (uint32_t)(uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 4u))))) + 4564u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x830113F8
extern "C" void sub_830113F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  const uint64_t a0_arg0__raw = ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 96u;  // original frame: stwu r1,-96(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 28u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 32u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 36u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    (void)(({ uint32_t _c1 = a0_arg0; ctx.r3.u64 = a0_arg0__raw; ctx.lr = 0x83011428u; sub_83011240(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
    uint32_t v3_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((v2_self) + 4u))));
    REX_STORE_U32(((uint32_t)((v2_self) + 12u)), (uint32_t)(int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v3_obj) + 4564u))))));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x83013768
extern "C" void sub_83013768(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x324ULL))))))); return; }
  }
}
// Guest address 0x83013770
extern "C" void sub_83013770(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1CULL)) * 4u)))); return; }
  }
}
// Guest address 0x83013778
extern "C" void sub_83013778(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x74ULL))))))); return; }
  }
}
// Guest address 0x83013780
extern "C" void sub_83013780(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_self) + 808u)))); return; }
  }
}
// Guest address 0x83013788
extern "C" void sub_83013788(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x32CULL))))))); return; }
  }
}
// Guest address 0x83013790
extern "C" void sub_83013790(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x330ULL))))))); return; }
  }
}
// Guest address 0x830137F0
extern "C" void sub_830137F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 828u)))); return; }
  }
}
// Guest address 0x830137F8
extern "C" void sub_830137F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x340ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x83013800
extern "C" void sub_83013800(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x340ULL)))))))); return; }
  }
}
// Guest address 0x83013810
extern "C" void sub_83013810(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x9CULL))))))); return; }
  }
}
// Guest address 0x83013818
extern "C" void sub_83013818(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x344ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x83013820
extern "C" void sub_83013820(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x344ULL))))))); return; }
  }
}
// Guest address 0x83013828
extern "C" void sub_83013828(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 100u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 104u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 108u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
  }
}
// Guest address 0x83013850
extern "C" void sub_83013850(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_obj) + 192u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x83013858
extern "C" void sub_83013858(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xC0ULL))))))); return; }
  }
}
// Guest address 0x83013860
extern "C" void sub_83013860(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_obj = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_obj) + 196u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x83013868
extern "C" void sub_83013868(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 196u)))); return; }
  }
}
// Guest address 0x83013880
extern "C" void sub_83013880(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x334ULL)))))))); return; }
  }
}
// Guest address 0x83013888
extern "C" void sub_83013888(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x33ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83013890
extern "C" void sub_83013890(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x33ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83013898
extern "C" void sub_83013898(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xD0ULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x830138A0
extern "C" void sub_830138A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v1_obj) + 208u)))); return; }
  }
}
// Guest address 0x830138B8
extern "C" void sub_830138B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x338ULL)))))))); return; }
  }
}
// Guest address 0x830138C0
extern "C" void sub_830138C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x36ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x830138C8
extern "C" void sub_830138C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xD8ULL))))))); return; }
  }
}
// Guest address 0x830138D0
extern "C" void sub_830138D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x34CULL))))), sw_stfs(a1_f));
  }
}
// Guest address 0x830138D8
extern "C" void sub_830138D8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x34CULL))))))); return; }
  }
}
// Guest address 0x830138F0
extern "C" void sub_830138F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_ptr2 = a1_arg1;
    REX_STORE_U32(((uint32_t)((v2_ptr) + 260u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 0u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 264u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 4u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 268u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 8u))))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 272u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 12u))))));
  }
}
// Guest address 0x83013918
extern "C" void sub_83013918(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    uint32_t v3_ptr1 = a1_arg1;
    int32_t v4_value = ((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr1) + 260u))));
    int32_t v5_value2 = ((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr1) + 264u))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 12u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr1) + 272u))))));
    int32_t v6_value3 = ((int32_t)REX_LOAD_U32(((uint32_t)((v3_ptr1) + 268u))));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 0u)), (uint32_t)(int32_t)(v4_value));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 4u)), (uint32_t)(int32_t)(v5_value2));
    REX_STORE_U32(((uint32_t)((v2_ptr) + 8u)), (uint32_t)(int32_t)(v6_value3));
  }
}
// Guest address 0x83014898
extern "C" void sub_83014898(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x7ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x830148A0
extern "C" void sub_830148A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x7ULL)) * 4u)))); return; }
  }
}
// Guest address 0x830148A8
extern "C" void sub_830148A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  double a1_b = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x8ULL)) * 4u)), sw_stfs(a1_b));
  }
}
// Guest address 0x830148B0
extern "C" void sub_830148B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x8ULL)) * 4u)))); return; }
  }
}
// Guest address 0x830148B8
extern "C" void sub_830148B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x9ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x830148C0
extern "C" void sub_830148C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x9ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83014960
extern "C" void sub_83014960(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xAULL)) * 4u)))); return; }
  }
}
// Guest address 0x83014968
extern "C" void sub_83014968(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xAULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83014970
extern "C" void sub_83014970(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2CULL))))))); return; }
  }
}
// Guest address 0x83014978
extern "C" void sub_83014978(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xBULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83014A28
extern "C" void sub_83014A28(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x11ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83014A30
extern "C" void sub_83014A30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x11ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83014A38
extern "C" void sub_83014A38(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x48ULL))))))); return; }
  }
}
// Guest address 0x83014A40
extern "C" void sub_83014A40(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x12ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83017948
extern "C" void sub_83017948(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x28ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83017978
extern "C" void sub_83017978(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xA4ULL))))))); return; }
  }
}
// Guest address 0x83022CD8
extern "C" void sub_83022CD8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 128u))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + 132u))))));
  }
}
// Guest address 0x83022CF0
extern "C" void sub_83022CF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  double a2_arg2 = ctx.f2.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 128u)), sw_stfs(a1_arg1));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 132u)), sw_stfs(a2_arg2));
  }
}
// Guest address 0x83022D68
extern "C" void sub_83022D68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_ptr = a0_arg0;
    REX_STORE_U32(a1_arg1, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 148u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 152u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 156u))))));
    REX_STORE_U32(a2_arg2, sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr) + 144u))))));
  }
}
// Guest address 0x83022D90
extern "C" void sub_83022D90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  double a2_farg0 = ctx.f1.f64;
  {
    uint32_t v3_ptr = a0_arg0;
    uint32_t v4_ptr2 = a1_arg1;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 148u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr2) + 0u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 152u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr2) + 4u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 156u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_ptr2) + 8u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 144u)), sw_stfs(a2_farg0));
  }
}
// Guest address 0x83022E68
extern "C" void sub_83022E68(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 172u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83022E70
extern "C" void sub_83022E70(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0xACULL))))))); return; }
  }
}
// Guest address 0x83024570
extern "C" void sub_83024570(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 16u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 20u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 24u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
  }
}
// Guest address 0x83024598
extern "C" void sub_83024598(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 28u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 32u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v2_self) + 36u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
}
// Guest address 0x830245C0
extern "C" void sub_830245C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 40u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 44u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 48u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
  }
}
// Guest address 0x830245E8
extern "C" void sub_830245E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 52u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 56u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 60u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
  }
}
// Guest address 0x83024608
extern "C" void sub_83024608(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x13ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024610
extern "C" void sub_83024610(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x13ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83024618
extern "C" void sub_83024618(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x10ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024620
extern "C" void sub_83024620(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 64u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83024628
extern "C" void sub_83024628(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x11ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024630
extern "C" void sub_83024630(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x11ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83024638
extern "C" void sub_83024638(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x48ULL))))))); return; }
  }
}
// Guest address 0x83024640
extern "C" void sub_83024640(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x12ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83024670
extern "C" void sub_83024670(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x14ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024678
extern "C" void sub_83024678(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_self) + 80u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83024680
extern "C" void sub_83024680(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x15ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024688
extern "C" void sub_83024688(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_self = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_self) + 84u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x830246A0
extern "C" void sub_830246A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) - (uint32_t)(((int32_t)0x8ULL))))))); return; }
  }
}
// Guest address 0x830246A8
extern "C" void sub_830246A8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x2ULL))))) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x830246B0
extern "C" void sub_830246B0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) - (uint32_t)(((int32_t)0x4ULL)))))))); return; }
  }
}
// Guest address 0x830246B8
extern "C" void sub_830246B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))) * 4u))) + 0u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83024C08
extern "C" void sub_83024C08(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 68u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 72u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 76u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
  }
}
// Guest address 0x83024C48
extern "C" void sub_83024C48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(((uint32_t)((a0_arg0) + 80u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 0u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 84u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 4u))))));
    REX_STORE_U32(((uint32_t)((a0_arg0) + 88u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + 8u))))));
  }
}
// Guest address 0x83024C88
extern "C" void sub_83024C88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x5CULL))))))); return; }
  }
}
// Guest address 0x83024C90
extern "C" void sub_83024C90(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f = ctx.f1.f64;
  {
    REX_STORE_U32(((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x5CULL)))))), sw_stfs(a1_f));
  }
}
// Guest address 0x83024C98
extern "C" void sub_83024C98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x18ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024CA0
extern "C" void sub_83024CA0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x18ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83024CA8
extern "C" void sub_83024CA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x19ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024CB0
extern "C" void sub_83024CB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_f1 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x19ULL)) * 4u)), sw_stfs(a1_f1));
  }
}
// Guest address 0x83024CB8
extern "C" void sub_83024CB8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1AULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024CC0
extern "C" void sub_83024CC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 104u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83024CC8
extern "C" void sub_83024CC8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1BULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024CD0
extern "C" void sub_83024CD0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 108u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83024CD8
extern "C" void sub_83024CD8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1CULL)) * 4u)))); return; }
  }
}
// Guest address 0x83024CE0
extern "C" void sub_83024CE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 112u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83024CE8
extern "C" void sub_83024CE8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x74ULL))))))); return; }
  }
}
// Guest address 0x83024CF0
extern "C" void sub_83024CF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 116u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83024D18
extern "C" void sub_83024D18(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) - (uint32_t)(((int32_t)0x8ULL))))))); return; }
  }
}
// Guest address 0x83024D20
extern "C" void sub_83024D20(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_obj = (((uint32_t)((a0_arg0) - (uint32_t)(((int32_t)0x8ULL)))));
    REX_STORE_U32(((uint32_t)((v2_obj) + 0u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x83024D30
extern "C" void sub_83024D30(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_obj = (((uint32_t)((a0_arg0) - (uint32_t)(((int32_t)0x4ULL)))));
    REX_STORE_U32(((uint32_t)((v2_obj) + 0u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x83025B88
extern "C" void sub_83025B88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = (((uint32_t)((((uint32_t)(a0_arg0))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x10ULL)))))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 92u)))); return; }
  }
}
// Guest address 0x83025B98
extern "C" void sub_83025B98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  double a2_farg0 = ctx.f1.f64;
  {
    uint32_t v3_self = ((uint32_t)(a0_arg0));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)((v3_self) + 92u))) + (uint32_t)(a1_arg1) * 16u))) + 0u)), sw_stfs(a2_farg0));
    REX_STORE_U8(((uint32_t)((v3_self) + 358u)), (uint8_t)(int8_t)(((int8_t)(((int32_t)0x1ULL)))));
  }
}
// Guest address 0x83025BB0
extern "C" void sub_83025BB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = (((uint32_t)((((uint32_t)(a0_arg0))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x10ULL)))))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 100u)))); return; }
  }
}
// Guest address 0x83025BC0
extern "C" void sub_83025BC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_p0 = (int32_t)ctx.r3.u64;
  int32_t a1_p1 = (int32_t)ctx.r4.u64;
  double a2_f0 = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((((int32_t)((uint32_t)((int32_t)((((int32_t)((uint32_t)((int32_t)(a0_p0)) + (uint32_t)((int32_t)((sw_shls32((int32_t)(a1_p1), (uint32_t)(((int32_t)0x4ULL))))))))))) + (uint32_t)((int32_t)(((int32_t)0x64ULL)))))))), sw_stfs(a2_f0));
  }
}
// Guest address 0x83025BD0
extern "C" void sub_83025BD0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_obj = (((uint32_t)((((uint32_t)(a0_arg0))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) * (uint32_t)((int32_t)(((int32_t)0x10ULL)))))))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_obj) + 104u)))); return; }
  }
}
// Guest address 0x83025BE0
extern "C" void sub_83025BE0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  int32_t a0_arg0 = (int32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  double a2_arg2 = ctx.f1.f64;
  {
    uint32_t v3_self = ((uint32_t)(a0_arg0));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)((v3_self) + 96u))) + (uint32_t)(a1_arg1) * 16u))) + 8u)), sw_stfs(a2_arg2));
  }
}
// Guest address 0x83025BF0
extern "C" void sub_83025BF0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  {
    uint32_t v2_ptr = a0_arg0;
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((v2_ptr) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) + (uint32_t)((int32_t)(((int32_t)0x6ULL)))))) * 16u))) + 0u)))); return; }
  }
}
// Guest address 0x83025C00
extern "C" void sub_83025C00(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  int32_t a1_arg1 = (int32_t)ctx.r4.u64;
  double a2_arg2 = ctx.f1.f64;
  {
    uint32_t v3_ptr = a0_arg0;
    REX_STORE_U32(((uint32_t)((((uint32_t)((v3_ptr) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(a1_arg1)) + (uint32_t)((int32_t)(((int32_t)0x6ULL)))))) * 16u))) + 0u)), sw_stfs(a2_arg2));
  }
}
// Guest address 0x83025CD0
extern "C" void sub_83025CD0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x50ULL)) * 4u)))); return; }
  }
}
// Guest address 0x83025CD8
extern "C" void sub_83025CD8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  double a1_v = ctx.f1.f64;
  {
    REX_STORE_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x50ULL)) * 4u)), sw_stfs(a1_v));
  }
}
// Guest address 0x83025D60
extern "C" void sub_83025D60(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_ptr = a0_arg0;
    REX_STORE_U32(((uint32_t)((v3_ptr) + 296u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 300u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 304u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 308u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 312u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))));
    REX_STORE_U32(((uint32_t)((v3_ptr) + 316u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))));
  }
}
// Guest address 0x83025D98
extern "C" void sub_83025D98(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x17CULL))))))); return; }
  }
}
// Guest address 0x83025DA0
extern "C" void sub_83025DA0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 380u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83025DA8
extern "C" void sub_83025DA8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x180ULL))))))); return; }
  }
}
// Guest address 0x83025DB0
extern "C" void sub_83025DB0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 384u)), sw_stfs(a1_arg1));
  }
}
// Guest address 0x83025E08
extern "C" void sub_83025E08(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x184ULL))))))); return; }
  }
}
// Guest address 0x83025E38
extern "C" void sub_83025E38(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((a0_p) - (uint32_t)(((int32_t)0x8ULL))))))); return; }
  }
}
// Guest address 0x83025E40
extern "C" void sub_83025E40(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_obj = (((uint32_t)((a0_arg0) - (uint32_t)(((int32_t)0x8ULL)))));
    REX_STORE_U32(((uint32_t)((v2_obj) + 0u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x83025E48
extern "C" void sub_83025E48(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((((uint32_t)((a0_p) - (uint32_t)(((int32_t)0x4ULL)))))))); return; }
  }
}
// Guest address 0x83025E50
extern "C" void sub_83025E50(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_farg0 = ctx.f1.f64;
  {
    uint32_t v2_obj = (((uint32_t)((a0_arg0) - (uint32_t)(((int32_t)0x4ULL)))));
    REX_STORE_U32(((uint32_t)((v2_obj) + 0u)), sw_stfs(a1_farg0));
  }
}
// Guest address 0x8302A428
extern "C" void sub_8302A428(PPCContext& __restrict ctx, uint8_t* base) {
  PPCVRegister a0_v = ctx.v1;
  int32_t a1_offset = (int32_t)ctx.r3.u64;
  uint32_t a2_base = (uint32_t)ctx.r4.u64;
  {
    sw_stvx(base, (((uint32_t)((a2_base) + (uint32_t)(a1_offset)))), a0_v);
  }
}
// Guest address 0x8302E3E8
extern "C" void sub_8302E3E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 52u)), sw_stfs(a1_arg1));
    REX_STORE_U8(((uint32_t)((v2_self) + 80u)), (uint8_t)(int8_t)(((int8_t)(((int32_t)0x0ULL)))));
  }
}
// Guest address 0x8302E3F8
extern "C" void sub_8302E3F8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  double a1_arg1 = ctx.f1.f64;
  {
    uint32_t v2_self = a0_arg0;
    REX_STORE_U32(((uint32_t)((v2_self) + 56u)), sw_stfs(a1_arg1));
    REX_STORE_U8(((uint32_t)((v2_self) + 80u)), (uint8_t)(int8_t)(((int8_t)(((int32_t)0x0ULL)))));
  }
}
// Guest address 0x8303F2F0
extern "C" void sub_8303F2F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    double v1_t = sw_rs(0x0.0p+0);
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v1_t));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v1_t));
    REX_STORE_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v1_t));
  }
}
// Guest address 0x8303F310
extern "C" void sub_8303F310(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B48U)); return; }
  }
}
// Guest address 0x8303F328
extern "C" void sub_8303F328(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82011EA0U)); return; }
  }
}
// Guest address 0x8303F340
extern "C" void sub_8303F340(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    uint32_t v2_leaf = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_leaf) + 32u)))); return; }
  }
}
// Guest address 0x8303F358
extern "C" void sub_8303F358(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    uint32_t v2_leaf = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_leaf) + 32u)))); return; }
  }
}
// Guest address 0x8303F370
extern "C" void sub_8303F370(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    uint32_t v2_leaf = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_leaf) + 28u)))); return; }
  }
}
// Guest address 0x8303F388
extern "C" void sub_8303F388(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    uint32_t v2_leaf = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_leaf) + 28u)))); return; }
  }
}
// Guest address 0x8303F3A0
extern "C" void sub_8303F3A0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    uint32_t v2_leaf = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_leaf) + 36u)))); return; }
  }
}
// Guest address 0x8303F3E8
extern "C" void sub_8303F3E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    uint32_t v2_ptr2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_ptr1) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr2) + 68u)))); return; }
  }
}
// Guest address 0x8303F400
extern "C" void sub_8303F400(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_ptr1 = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    uint32_t v2_ptr2 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_ptr1) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v2_ptr2) + 72u)))); return; }
  }
}
// Guest address 0x830441E8
extern "C" void sub_830441E8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_obj = a0_arg0;
    int32_t v2_index = ((int32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 12u))));
    if (((uint8_t)(((int32_t)(v2_index)) >= ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint32_t v3_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_obj) + 4u))));
      uint32_t v4_elem = ((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 56u))))) + (uint32_t)(v2_index) * 136u));
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v4_elem) + 104u)))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82000B48U)); return; }
  }
}
// Guest address 0x83044218
extern "C" void sub_83044218(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    int32_t v2_index;
    (void)((v2_index = (int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 12u)))))));
    if (((uint8_t)(((int32_t)(v2_index)) >= ((int32_t)(((int32_t)0x0ULL))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u))))) + 56u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(v2_index)) * (uint32_t)((int32_t)(((int32_t)0x88ULL))))))))))) + 100u)))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(0x82011EA0U)); return; }
  }
}
// Guest address 0x83044248
extern "C" void sub_83044248(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    int32_t v2_index = ((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 12u))));
    if (((uint8_t)(((int32_t)(v2_index)) >= ((int32_t)(((int32_t)0x0ULL))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)(((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u))))) + 56u)))))) + ((uint32_t)(((uint32_t)(((int32_t)((uint32_t)((int32_t)(v2_index)) * (uint32_t)((int32_t)(((int32_t)0x88ULL))))))))))))) + (uint32_t)(((int32_t)0x50ULL))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u))))) + 4u))))) + 32u)))); return; }
  }
}
// Guest address 0x83044280
extern "C" void sub_83044280(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    int32_t v2_index = ((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 12u))));
    if (((uint8_t)(((int32_t)(v2_index)) >= ((int32_t)(((int32_t)0x0ULL))))))
    {
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)(((((uint32_t)(((uint32_t)(((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u))))) + 56u)))))) + ((uint32_t)(((uint32_t)(((int32_t)((uint32_t)((int32_t)(v2_index)) * (uint32_t)((int32_t)(((int32_t)0x88ULL))))))))))))) + (uint32_t)(((int32_t)0x54ULL))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u))))) + 4u))))) + 32u)))); return; }
  }
}
// Guest address 0x830442B8
extern "C" void sub_830442B8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    int32_t v1_index = ((int32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 12u))));
    if (((uint8_t)(((int32_t)(v1_index)) >= ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint32_t v2_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
      uint32_t v3_ptr2 = (((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 56u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(v1_index)) * (uint32_t)((int32_t)(((int32_t)0x88ULL)))))))));
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 88u)))); return; }
    }
    uint32_t v4_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    uint32_t v5_ptr3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr3) + 28u)))); return; }
  }
}
// Guest address 0x830442F0
extern "C" void sub_830442F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_a = a0_arg0;
    int32_t v2_value = ((int32_t)REX_LOAD_U32(((uint32_t)((v1_a) + 12u))));
    if (((uint8_t)(((int32_t)(v2_value)) >= ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint32_t v3_base = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_a) + 4u))));
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v3_base) + 56u))))) + (uint32_t)(v2_value) * 136u))) + 92u)))); return; }
    }
    uint32_t v4_p = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_a) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v4_p) + 4u))))) + 28u)))); return; }
  }
}
// Guest address 0x83044328
extern "C" void sub_83044328(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  {
    int32_t v1_idx = ((int32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0xCULL)))))));
    if (((uint8_t)(((int32_t)(v1_idx)) >= ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint32_t v2_base = ((uint32_t)REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x4ULL)))))))) + (uint32_t)(((int32_t)0x38ULL)))))));
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)((v2_base) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(v1_idx)) * (uint32_t)((int32_t)(((int32_t)0x88ULL))))))))) + (uint32_t)(((int32_t)0x60ULL))))))); return; }
    }
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x4ULL)))))))) + (uint32_t)(((int32_t)0x4ULL)))))))) + (uint32_t)(((int32_t)0x24ULL))))))); return; }
  }
}
// Guest address 0x83044390
extern "C" void sub_83044390(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    int32_t v1_index = ((int32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 12u))));
    if (((uint8_t)(((int32_t)(v1_index)) >= ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint32_t v2_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
      uint32_t v3_ptr2 = (((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 56u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(v1_index)) * (uint32_t)((int32_t)(((int32_t)0x88ULL)))))))));
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_ptr2) + 108u)))); return; }
    }
    uint32_t v4_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((a0_arg0) + 4u))));
    uint32_t v5_ptr3 = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr) + 4u))));
    { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v5_ptr3) + 68u)))); return; }
  }
}
// Guest address 0x830443C8
extern "C" void sub_830443C8(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    uint32_t v1_self = a0_arg0;
    if (((uint8_t)(((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 12u)))))) >= ((int32_t)(((int32_t)0x0ULL))))))
    {
      uint32_t v2_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u))));
      uint32_t v3_value = (((uint32_t)((((uint32_t)REX_LOAD_U32(((uint32_t)((v2_ptr) + 56u))))) + (uint32_t)(((int32_t)((uint32_t)((int32_t)(((int32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 12u)))))) * (uint32_t)((int32_t)(((int32_t)0x88ULL)))))))));
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v3_value) + 112u)))); return; }
    }
    else
    {
      uint32_t v4_ptr = ((uint32_t)REX_LOAD_U32(((uint32_t)((v1_self) + 4u))));
      uint32_t v5_value = ((uint32_t)REX_LOAD_U32(((uint32_t)((v4_ptr) + 4u))));
      { ctx.f1.f64 = sw_lfs(REX_LOAD_U32(((uint32_t)((v5_value) + 72u)))); return; }
    }
  }
}
// Guest address 0x830502C0
extern "C" void sub_830502C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_a = (uint32_t)ctx.r3.u64;
  uint32_t a1_b = (uint32_t)ctx.r4.u64;
  {
    REX_STORE_U32(a0_a, (uint32_t)(uint32_t)(((uint32_t)(0x82092F4CU))));
    REX_STORE_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x4ULL))))), (uint32_t)(uint32_t)(a1_b));
    REX_STORE_U32((((uint32_t)((a0_a) + (uint32_t)(((int32_t)0x10ULL))))), sw_stfs(sw_lfs(REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((((uint32_t)REX_LOAD_U32((((uint32_t)((a1_b) + (uint32_t)(((int32_t)0x4ULL)))))))) + (uint32_t)(((int32_t)0x38ULL)))))))) + (uint32_t)(((int32_t)0xE0ULL)))))))));
  }
}
// Guest address 0x830532D0
extern "C" void sub_830532D0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  {
    if (((uint8_t)(((((uint8_t)(((((uint8_t)!sw_fgt(sw_fabs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))), sw_lfd(REX_LOAD_U64(0x82023660U)))))) && ((((uint8_t)!sw_fgt(sw_fabs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))), sw_lfd(REX_LOAD_U64(0x82023660U)))))))))) && ((((uint8_t)!sw_fgt(sw_fabs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_arg0) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))), sw_lfd(REX_LOAD_U64(0x82023660U)))))))))
    {
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x830567F0
extern "C" void sub_830567F0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    if (((uint8_t)((((uint8_t)((((uint8_t)!sw_fgt(sw_fabs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))), sw_lfd(REX_LOAD_U64(0x82023660U))))) && (((uint8_t)!sw_fgt(sw_fabs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))), sw_lfd(REX_LOAD_U64(0x82023660U)))))))) && (((uint8_t)!sw_fgt(sw_fabs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))), sw_lfd(REX_LOAD_U64(0x82023660U))))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x8305DAC0
extern "C" void sub_8305DAC0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    double v1_a = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u))));
    if (sw_fgt(sw_fabs(v1_a), sw_lfd(REX_LOAD_U64(0x82023660U))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    double v2_b = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1ULL)) * 4u))));
    if (sw_fgt(sw_fabs(v2_b), sw_lfd(REX_LOAD_U64(0x82023660U))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
    double v3_c = sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u))));
    if (((uint8_t)!sw_fgt(sw_fabs(v3_c), sw_lfd(REX_LOAD_U64(0x82023660U)))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x83060678
extern "C" void sub_83060678(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_p = (uint32_t)ctx.r3.u64;
  {
    if (((uint8_t)((((uint8_t)((((uint8_t)!sw_fgt(sw_fabs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x0ULL)) * 4u))))), sw_lfd(REX_LOAD_U64(0x82023660U))))) && (((uint8_t)!sw_fgt(sw_fabs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x1ULL)) * 4u))))), sw_lfd(REX_LOAD_U64(0x82023660U)))))))) && (((uint8_t)!sw_fgt(sw_fabs(sw_lfs(REX_LOAD_U32(((uint32_t)((a0_p) + (uint32_t)(((int32_t)0x2ULL)) * 4u))))), sw_lfd(REX_LOAD_U64(0x82023660U))))))))
      { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x1ULL)); return; }
    { ctx.r3.s64 = (int64_t)(int32_t)(int32_t)(((int32_t)0x0ULL)); return; }
  }
}
// Guest address 0x83067F88
extern "C" void sub_83067F88(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  uint32_t a0_arg0 = (uint32_t)ctx.r3.u64;
  uint32_t a1_arg1 = (uint32_t)ctx.r4.u64;
  uint32_t a2_arg2 = (uint32_t)ctx.r5.u64;
  {
    uint32_t v3_ptr = a0_arg0;
    uint32_t v4_value = ((uint32_t)REX_LOAD_U32(((uint32_t)((v3_ptr) + 4u))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_value) + 48u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_value) + 52u))))));
    REX_STORE_U32(((uint32_t)((a1_arg1) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_value) + 56u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_value) + 60u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_value) + 64u))))));
    REX_STORE_U32(((uint32_t)((a2_arg2) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(sw_lfs(REX_LOAD_U32(((uint32_t)((v4_value) + 68u))))));
  }
}
// Guest address 0x8306CA70
extern "C" void sub_8306CA70(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398A970U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x8306CA90
extern "C" void sub_8306CA90(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398A8D0U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x8306CAB0
extern "C" void sub_8306CAB0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398A8B0U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x8306CAD0
extern "C" void sub_8306CAD0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AC00U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x8306CAF0
extern "C" void sub_8306CAF0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398A8C0U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x8306CB10
extern "C" void sub_8306CB10(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AA00U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x8306CB30
extern "C" void sub_8306CB30(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398A890U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8306CBE0
extern "C" void sub_8306CBE0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8398AD80U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8306CC70
extern "C" void sub_8306CC70(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398A8A0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x8306CC90
extern "C" void sub_8306CC90(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398A920U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x83070B48
extern "C" void sub_83070B48(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AF50U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x83070B68
extern "C" void sub_83070B68(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AF20U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x83070B88
extern "C" void sub_83070B88(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AF00U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x83070BA8
extern "C" void sub_83070BA8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AF80U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x83070BC8
extern "C" void sub_83070BC8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AF10U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x83070BE8
extern "C" void sub_83070BE8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AF70U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x83070C08
extern "C" void sub_83070C08(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AEE0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x83070C28
extern "C" void sub_83070C28(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AF60U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x83070C88
extern "C" void sub_83070C88(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x8398AFB0U, v0_value);
    (void)(((void)(sw_lfs(v0_value.u32[3]))));
  }
}
// Guest address 0x83070CB8
extern "C" void sub_83070CB8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8398AFC0U, v0_value);
    (void)(((void)(sw_lfs(v0_value.u32[3]))));
  }
}
// Guest address 0x83070D00
extern "C" void sub_83070D00(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8398AFA0U, v0_value);
    (void)(((void)(sw_lfs(v0_value.u32[3]))));
  }
}
// Guest address 0x83070D48
extern "C" void sub_83070D48(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AEF0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x83070D68
extern "C" void sub_83070D68(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AF40U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x83070DD8
extern "C" void sub_83070DD8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B040U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x83070DF8
extern "C" void sub_83070DF8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B010U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x83070E18
extern "C" void sub_83070E18(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AFF0U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x83070E38
extern "C" void sub_83070E38(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B070U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x83070E58
extern "C" void sub_83070E58(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B000U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x83070E78
extern "C" void sub_83070E78(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B060U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x83070E98
extern "C" void sub_83070E98(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AFD0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x83070EB8
extern "C" void sub_83070EB8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B050U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x83070ED8
extern "C" void sub_83070ED8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B020U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x83070EF8
extern "C" void sub_83070EF8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B080U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x83070F18
extern "C" void sub_83070F18(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x8398B0A0U, v0_value);
  }
}
// Guest address 0x83070F48
extern "C" void sub_83070F48(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8398B0B0U, v0_value);
  }
}
// Guest address 0x83070F90
extern "C" void sub_83070F90(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8398B090U, sw_lvx(base, ((uint32_t)((((uint32_t)(fp + -16))) + 0u))));
  }
}
// Guest address 0x83070FD8
extern "C" void sub_83070FD8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398AFE0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x83070FF8
extern "C" void sub_83070FF8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B030U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x83071018
extern "C" void sub_83071018(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B130U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x83071038
extern "C" void sub_83071038(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B100U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x83071058
extern "C" void sub_83071058(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B0E0U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x83071078
extern "C" void sub_83071078(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B160U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x83071098
extern "C" void sub_83071098(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B0F0U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830710B8
extern "C" void sub_830710B8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B150U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830710D8
extern "C" void sub_830710D8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B0C0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830710F8
extern "C" void sub_830710F8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B140U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x83071118
extern "C" void sub_83071118(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B110U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x83071138
extern "C" void sub_83071138(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B170U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x83071158
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_83071158(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_83071158(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x8398B190U, v0_value);
  }
}
// Guest address 0x83071188
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_83071188(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_83071188(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8398B1A0U, v0_value);
  }
}
// Guest address 0x830711D0
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_830711D0(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_830711D0(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8398B180U, v0_value);
  }
}
// Guest address 0x83071218
extern "C" void sub_83071218(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B0D0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x83071238
extern "C" void sub_83071238(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B120U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x83071278
extern "C" void sub_83071278(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B240U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x83071298
extern "C" void sub_83071298(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B1F0U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830712B8
extern "C" void sub_830712B8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B1D0U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830712D8
extern "C" void sub_830712D8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B2A0U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830712F8
extern "C" void sub_830712F8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B1E0U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x83071318
extern "C" void sub_83071318(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B260U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x83071338
extern "C" void sub_83071338(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B1B0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x83071358
extern "C" void sub_83071358(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B250U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x83071378
extern "C" void sub_83071378(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B220U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x83071398
extern "C" void sub_83071398(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B2B0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830713B8
extern "C" void sub_830713B8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x8398B2D0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830713E8
extern "C" void sub_830713E8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8398B2E0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x83071430
extern "C" void sub_83071430(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8398B2C0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x83071478
extern "C" void sub_83071478(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B1C0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x83071498
extern "C" void sub_83071498(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B230U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830719C0
extern "C" void sub_830719C0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  {
    REX_STORE_U32((((uint32_t)((((uint32_t)(0x8398B310U))) + (uint32_t)(((int32_t)0x4ULL))))), sw_stfs(sw_lfs(REX_LOAD_U32(0x8398B2FCU))));
    (void)(({ uint32_t _c1 = ((uint32_t)(0x830E6678U)); ctx.r3.u64 = (uint64_t)_c1; ctx.r1.u64 = sp0; ctx.lr = lr0; sub_82DD6348(ctx, base); ctx.fpscr.DisableFlushMode(); (int32_t)ctx.r3.u64; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
// Guest address 0x830719E0
extern "C" void sub_830719E0(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  {
    REX_STORE_U32(0x8398B2FCU, sw_stfs(sw_lfs(REX_LOAD_U32(0x838DDEF0U))));
  }
}
// Guest address 0x83071A48
extern "C" void sub_83071A48(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B3A0U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x83071A68
extern "C" void sub_83071A68(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B370U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x83071A88
extern "C" void sub_83071A88(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B350U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x83071AA8
extern "C" void sub_83071AA8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B3D0U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x83071AC8
extern "C" void sub_83071AC8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B360U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x83071AE8
extern "C" void sub_83071AE8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B3C0U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x83071B08
extern "C" void sub_83071B08(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B330U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x83071B28
extern "C" void sub_83071B28(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B3B0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x83071B48
extern "C" void sub_83071B48(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B380U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x83071B68
extern "C" void sub_83071B68(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B3E0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x83071B88
extern "C" void sub_83071B88(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x8398B400U, v0_value);
  }
}
// Guest address 0x83071BB8
extern "C" void sub_83071BB8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8398B410U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x83071C00
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_83071C00(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_83071C00(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8398B3F0U, v0_value);
  }
}
// Guest address 0x83071C48
extern "C" void sub_83071C48(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B340U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x83071C68
extern "C" void sub_83071C68(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8398B390U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x83071EE8
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_83071EE8(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_83071EE8(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8399B5C0U, v0_value);
  }
}
// Guest address 0x83071F30
extern "C" void sub_83071F30(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399B5A0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x83071F50
extern "C" void sub_83071F50(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399B590U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x83071F70
extern "C" void sub_83071F70(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399B580U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x83071F90
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_83071F90(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_83071F90(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x8399B570U, v0_value);
  }
}
// Guest address 0x8307D220
extern "C" void sub_8307D220(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D0F0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8307D240
extern "C" void sub_8307D240(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D0E0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x8307D260
extern "C" void sub_8307D260(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D0D0U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x8307D2A0
extern "C" void sub_8307D2A0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10203ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x4050607ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10111213ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x18191A1BULL)))));
    sw_stvx(base, 0x8399D240U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D2E8
extern "C" void sub_8307D2E8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x8090A0BULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x14151617ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10203ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10203ULL)))));
    sw_stvx(base, 0x8399D250U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D328
extern "C" void sub_8307D328(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10203ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10111213ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1C1D1E1FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0xC0D0E0FULL)))));
    sw_stvx(base, 0x8399D260U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D370
extern "C" void sub_8307D370(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x18191A1BULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x4050607ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x14151617ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0xC0D0E0FULL)))));
    sw_stvx(base, 0x8399D270U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D3B8
extern "C" void sub_8307D3B8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10111213ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x14151617ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x8090A0BULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0xC0D0E0FULL)))));
    sw_stvx(base, 0x8399D280U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D400
extern "C" void sub_8307D400(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10203ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x4050607ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10111213ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x14151617ULL)))));
    sw_stvx(base, 0x8399D290U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D448
extern "C" void sub_8307D448(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x8090A0BULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x8090A0BULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x18191A1BULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x18191A1BULL)))));
    sw_stvx(base, 0x8399D2A0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D480
extern "C" void sub_8307D480(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10203ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x8090A0BULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10111213ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x14151617ULL)))));
    sw_stvx(base, 0x8399D2B0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D4C8
extern "C" void sub_8307D4C8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x4050607ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x4050607ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x18191A1BULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x18191A1BULL)))));
    sw_stvx(base, 0x8399D2C0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D500
extern "C" void sub_8307D500(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10203ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x18191A1BULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x14151617ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x8090A0BULL)))));
    sw_stvx(base, 0x8399D2D0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D548
extern "C" void sub_8307D548(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x10111213ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x4050607ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1C1D1E1FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0xC0D0E0FULL)))));
    sw_stvx(base, 0x8399D2E0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D590
extern "C" void sub_8307D590(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)0x18191A1BULL)));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)0x10111213ULL)));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)0x10203ULL)));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0x8090A0BULL)));
    sw_stvx(base, 0x8399D2F0U, v0_v);
  }
}
// Guest address 0x8307D5D8
extern "C" void sub_8307D5D8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x8399D230U, v0_v);
  }
}
// Guest address 0x8307D608
extern "C" void sub_8307D608(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D220U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x8307D628
extern "C" void sub_8307D628(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D210U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8307D648
extern "C" void sub_8307D648(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D200U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x8307D668
extern "C" void sub_8307D668(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D1F0U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x8307D780
extern "C" void sub_8307D780(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8399D400U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D7C8
extern "C" void sub_8307D7C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D330U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8307D7E8
extern "C" void sub_8307D7E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D320U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x8307D808
extern "C" void sub_8307D808(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D310U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x8307D828
extern "C" void sub_8307D828(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x8399D300U, v0_v);
  }
}
// Guest address 0x8307D900
extern "C" void sub_8307D900(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8399D4F0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307D948
extern "C" void sub_8307D948(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D4E0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8307D968
extern "C" void sub_8307D968(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D4D0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x8307D988
extern "C" void sub_8307D988(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D4C0U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x8307DA58
extern "C" void sub_8307DA58(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D530U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x8307DA78
extern "C" void sub_8307DA78(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D590U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x8307DA98
extern "C" void sub_8307DA98(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D500U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8307DAB8
extern "C" void sub_8307DAB8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D580U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x8307DB18
extern "C" void sub_8307DB18(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x8399D5D0U, v0_v);
  }
}
// Guest address 0x8307DB48
extern "C" void sub_8307DB48(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x8399D5E0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307DB90
extern "C" void sub_8307DB90(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8399D5C0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307DBD8
extern "C" void sub_8307DBD8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D510U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x8307DBF8
extern "C" void sub_8307DBF8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D560U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x8307DC18
extern "C" void sub_8307DC18(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D660U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x8307DC38
extern "C" void sub_8307DC38(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D630U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x8307DC58
extern "C" void sub_8307DC58(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D610U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x8307DC78
extern "C" void sub_8307DC78(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D690U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x8307DC98
extern "C" void sub_8307DC98(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D620U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x8307DCB8
extern "C" void sub_8307DCB8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D680U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x8307DCD8
extern "C" void sub_8307DCD8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D5F0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8307DCF8
extern "C" void sub_8307DCF8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D670U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x8307DD18
extern "C" void sub_8307DD18(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D640U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x8307DD38
extern "C" void sub_8307DD38(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D6A0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x8307E0B8
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_8307E0B8(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_8307E0B8(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0xFFULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0xFFULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0xFFULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x8399D750U, v0_value);
  }
}
// Guest address 0x8307E0E8
extern "C" void sub_8307E0E8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x7FFFULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x7FFFULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x7FFFULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x8399D760U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8307E118
extern "C" void sub_8307E118(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D770U, sw_lvx(base, 0x821F8790U));
  }
}
// Guest address 0x8307E138
extern "C" void sub_8307E138(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D780U, sw_lvx(base, 0x821F87A0U));
  }
}
// Guest address 0x8307E158
extern "C" void sub_8307E158(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D790U, sw_lvx(base, 0x821F87B0U));
  }
}
// Guest address 0x8307E228
extern "C" void sub_8307E228(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D710U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x8307E248
extern "C" void sub_8307E248(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D700U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x8307E268
extern "C" void sub_8307E268(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D6F0U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x8307E288
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_8307E288(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_8307E288(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)~(uint32_t)(((uint32_t)0x0ULL)))));
    sw_stvx(base, 0x8399D6E0U, v0_value);
  }
}
// Guest address 0x8307E8F0
extern "C" void sub_8307E8F0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D940U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8307E910
extern "C" void sub_8307E910(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D930U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x8307E930
extern "C" void sub_8307E930(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D920U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x8307E950
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_8307E950(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_8307E950(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8399D8D0U, v0_value);
  }
}
// Guest address 0x83080218
#if defined(KID_RESNAP2_SHADOW)
extern "C" void kid_resnap2_plain_83080218(PPCContext& __restrict ctx, uint8_t* base) {
#else
extern "C" void sub_83080218(PPCContext& __restrict ctx, uint8_t* base) {
#endif
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)~(uint32_t)(((uint32_t)0x0ULL)))));
    sw_stvx(base, 0x8399D9A0U, v0_value);
  }
}
// Guest address 0x83080248
extern "C" void sub_83080248(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D990U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x83080268
extern "C" void sub_83080268(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D980U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x83080288
extern "C" void sub_83080288(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D970U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830802A8
extern "C" void sub_830802A8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x8399D960U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830802C8
extern "C" void sub_830802C8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8399D950U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x83081918
extern "C" void sub_83081918(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8399DDC0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x83082120
extern "C" void sub_83082120(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    double v1_unused = sw_lfs(v0_value.u32[3]);
    sw_stvx(base, 0x8399EEF0U, v0_value);
  }
}
// Guest address 0x83082600
extern "C" void sub_83082600(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8399EF60U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x83084230
extern "C" void sub_83084230(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    double v1_unused = sw_lfs(v0_value.u32[3]);
    sw_stvx(base, 0x8399F4B0U, v0_value);
  }
}
// Guest address 0x83084260
extern "C" void sub_83084260(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    double v1_unused = sw_lfs(v0_value.u32[3]);
    sw_stvx(base, 0x8399F140U, v0_value);
  }
}
// Guest address 0x83084870
extern "C" void sub_83084870(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    double v1_unused = sw_lfs(v0_value.u32[3]);
    sw_stvx(base, 0x8399F4C0U, v0_value);
  }
}
// Guest address 0x83085100
extern "C" void sub_83085100(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8399F910U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x83086480
extern "C" void sub_83086480(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x8399FC00U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8308A660
extern "C" void sub_8308A660(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A33B0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8308A7E8
extern "C" void sub_8308A7E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A3A50U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x8308A808
extern "C" void sub_8308A808(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A3A40U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x8308A828
extern "C" void sub_8308A828(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A3A30U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x8308A848
extern "C" void sub_8308A848(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A39E0U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x8308A868
extern "C" void sub_8308A868(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A39D0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8308A888
extern "C" void sub_8308A888(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A39C0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x8308A8A8
extern "C" void sub_8308A8A8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A39B0U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x8308A8C8
extern "C" void sub_8308A8C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A39A0U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x8308A8E8
extern "C" void sub_8308A8E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A3990U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x8308A908
extern "C" void sub_8308A908(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A3980U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8308AC38
extern "C" void sub_8308AC38(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A3A60U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8308AD68
extern "C" void sub_8308AD68(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A3B00U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8308ADB0
extern "C" void sub_8308ADB0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A3AF0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8308B2B8
extern "C" void sub_8308B2B8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A3D80U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x8308B2E8
extern "C" void sub_8308B2E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A3D70U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x8308B308
extern "C" void sub_8308B308(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A3D60U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x8308B328
extern "C" void sub_8308B328(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A3D50U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830A4CC8
extern "C" void sub_830A4CC8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A3DA0U, v0_v);
  }
}
// Guest address 0x830A4CF8
extern "C" void sub_830A4CF8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A3D90U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A4DB0
extern "C" void sub_830A4DB0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839A5880U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A4DF8
extern "C" void sub_830A4DF8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A5870U, v0_v);
  }
}
// Guest address 0x830A4E28
extern "C" void sub_830A4E28(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A5860U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A4E80
extern "C" void sub_830A4E80(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A5890U, v0_v);
  }
}
// Guest address 0x830A4EB0
extern "C" void sub_830A4EB0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x839A58C0U, v0_v);
  }
}
// Guest address 0x830A4EE0
extern "C" void sub_830A4EE0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x839A58D0U, v0_v);
  }
}
// Guest address 0x830A4F10
extern "C" void sub_830A4F10(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x839A58E0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A4F40
extern "C" void sub_830A4F40(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x839A58F0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A4F70
extern "C" void sub_830A4F70(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A5900U, sw_lvx(base, 0x821F87C0U));
  }
}
// Guest address 0x830A4FB0
extern "C" void sub_830A4FB0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A5920U, sw_lvx(base, 0x821F87E0U));
  }
}
// Guest address 0x830A4FD0
extern "C" void sub_830A4FD0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A5930U, sw_lvx(base, 0x821F87F0U));
  }
}
// Guest address 0x830A4FF0
extern "C" void sub_830A4FF0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_zero{};
    PPCVRegister v1_ones{};
    (v1_ones.u32[3] = (uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    (v1_ones.u32[2] = (uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    (v1_ones.u32[1] = (uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    (v1_ones.u32[0] = (uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    (v0_zero.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_zero.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_zero.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_zero.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, ((uint32_t)((0x839A5950U) + (uint32_t)(((int32_t)0x1ULL)) * 16u)), v0_zero);
    sw_stvx(base, ((uint32_t)((0x839A5950U) + (uint32_t)(((int32_t)0x0ULL)) * 16u)), v1_ones);
  }
}
// Guest address 0x830A5058
extern "C" void sub_830A5058(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_t{};
    double v1_value;
    (v0_t.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_t.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_t.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_t.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    (void)((v1_value = (sw_lfs(v0_t.u32[3]))));
    sw_stvx(base, 0x839A5940U, v0_t);
  }
}
// Guest address 0x830A50A0
extern "C" void sub_830A50A0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_mask{};
    (v0_mask.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_mask.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_mask.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_mask.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A58B0U, v0_mask);
  }
}
// Guest address 0x830A5138
extern "C" void sub_830A5138(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A5AA0U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830A5158
extern "C" void sub_830A5158(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A5A90U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830A5178
extern "C" void sub_830A5178(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A5A80U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830A5198
extern "C" void sub_830A5198(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A5A70U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830A51D8
extern "C" void sub_830A51D8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_t{};
    double v1_value;
    (v0_t.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_t.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_t.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_t.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    (void)((v1_value = (sw_lfs(v0_t.u32[3]))));
    sw_stvx(base, 0x839A5A50U, v0_t);
  }
}
// Guest address 0x830A5208
extern "C" void sub_830A5208(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_t{};
    double v1_value;
    (v0_t.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_t.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_t.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_t.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    (void)((v1_value = (sw_lfs(v0_t.u32[3]))));
    sw_stvx(base, 0x839A5A00U, v0_t);
  }
}
// Guest address 0x830A53B0
extern "C" void sub_830A53B0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A5AB0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A5420
extern "C" void sub_830A5420(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x839A5B60U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A5568
extern "C" void sub_830A5568(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x4ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x4ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x4ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x839A5B70U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A5598
extern "C" void sub_830A5598(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x2ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x2ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x2ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x839A5B80U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A55C8
extern "C" void sub_830A55C8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    sw_stvx(base, 0x839A5B90U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A5770
extern "C" void sub_830A5770(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A5BC0U, sw_lvx(base, ((uint32_t)((((uint32_t)(fp + -16))) + 0u))));
  }
}
// Guest address 0x830A57E0
extern "C" void sub_830A57E0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A5CE0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A5828
extern "C" void sub_830A5828(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A5CD0U, sw_lvx(base, ((uint32_t)((((uint32_t)(fp + -16))) + 0u))));
  }
}
// Guest address 0x830A6158
extern "C" void sub_830A6158(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A5F80U, sw_lvx(base, 0x821F8800U));
  }
}
// Guest address 0x830A6678
extern "C" void sub_830A6678(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A5FA0U, sw_lvx(base, ((uint32_t)((((uint32_t)(fp + -16))) + 0u))));
  }
}
// Guest address 0x830A66A8
extern "C" void sub_830A66A8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A5F70U, sw_lvx(base, ((uint32_t)((((uint32_t)(fp + -16))) + 0u))));
  }
}
// Guest address 0x830A67D0
extern "C" void sub_830A67D0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)((((uint32_t)(fp + -16))) + 0u))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A5FC0U, sw_lvx(base, ((uint32_t)((((uint32_t)(fp + -16))) + 0u))));
  }
}
// Guest address 0x830A6818
extern "C" void sub_830A6818(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A5FB0U, v0_v);
  }
}
// Guest address 0x830A6878
extern "C" void sub_830A6878(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6080U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830A6898
extern "C" void sub_830A6898(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6070U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830A68B8
extern "C" void sub_830A68B8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6060U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830A68D8
extern "C" void sub_830A68D8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6050U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830A68F8
extern "C" void sub_830A68F8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6040U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830A6918
extern "C" void sub_830A6918(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6030U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830A6938
extern "C" void sub_830A6938(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A6020U, v0_v);
  }
}
// Guest address 0x830A7668
extern "C" void sub_830A7668(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6200U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830A7688
extern "C" void sub_830A7688(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A61F0U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830A76A8
extern "C" void sub_830A76A8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A61E0U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830A76C8
extern "C" void sub_830A76C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A61D0U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830A76E8
extern "C" void sub_830A76E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A61C0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830A7708
extern "C" void sub_830A7708(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A61B0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830A7728
extern "C" void sub_830A7728(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A61A0U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830A7748
extern "C" void sub_830A7748(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A6160U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7790
extern "C" void sub_830A7790(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)~(uint32_t)(((uint32_t)0x0ULL)))));
    sw_stvx(base, 0x839A6150U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A77C0
extern "C" void sub_830A77C0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839A62A0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7808
extern "C" void sub_830A7808(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6290U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830A7828
extern "C" void sub_830A7828(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6280U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830A7848
extern "C" void sub_830A7848(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6270U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830A7868
extern "C" void sub_830A7868(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6260U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830A7888
extern "C" void sub_830A7888(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A6250U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A78D0
extern "C" void sub_830A78D0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A6240U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7910
extern "C" void sub_830A7910(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839A6360U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7958
extern "C" void sub_830A7958(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6300U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830A7978
extern "C" void sub_830A7978(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A62F0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830A7998
extern "C" void sub_830A7998(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A62E0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830A79B8
extern "C" void sub_830A79B8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A62D0U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830A79D8
extern "C" void sub_830A79D8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A62C0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7A20
extern "C" void sub_830A7A20(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A62B0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7A50
extern "C" void sub_830A7A50(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839A6390U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7A98
extern "C" void sub_830A7A98(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A6380U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7AC8
extern "C" void sub_830A7AC8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A6370U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7C88
extern "C" void sub_830A7C88(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A6430U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A7DF8
extern "C" void sub_830A7DF8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6640U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830A7E18
extern "C" void sub_830A7E18(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6630U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830A7E38
extern "C" void sub_830A7E38(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6620U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830A7E58
extern "C" void sub_830A7E58(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6610U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830A7E78
extern "C" void sub_830A7E78(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6600U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830A7E98
extern "C" void sub_830A7E98(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A65F0U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830A7EB8
extern "C" void sub_830A7EB8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A65D0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A83A8
extern "C" void sub_830A83A8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A66C0U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830A83C8
extern "C" void sub_830A83C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A66B0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830A83E8
extern "C" void sub_830A83E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A66A0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830A8408
extern "C" void sub_830A8408(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839A6690U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830A8428
extern "C" void sub_830A8428(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A6680U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A8458
extern "C" void sub_830A8458(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A6650U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A84D0
extern "C" void sub_830A84D0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A66E0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830A8518
extern "C" void sub_830A8518(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A66D0U, v0_v);
  }
}
// Guest address 0x830A85C0
extern "C" void sub_830A85C0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A66F0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830AD298
extern "C" void sub_830AD298(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A6B60U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830AFBA0
extern "C" void sub_830AFBA0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839A83C0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830AFBD0
extern "C" void sub_830AFBD0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A7710U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B19F0
extern "C" void sub_830B19F0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839A83D0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B2A70
extern "C" void sub_830B2A70(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AC2E0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B3008
extern "C" void sub_830B3008(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AD450U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B30C8
extern "C" void sub_830B30C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AD7C0U, v0_v);
  }
}
// Guest address 0x830B32C8
extern "C" void sub_830B32C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AD830U, v0_v);
  }
}
// Guest address 0x830B36E8
extern "C" void sub_830B36E8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AD8E0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B3E10
extern "C" void sub_830B3E10(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839ADA20U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B3E58
extern "C" void sub_830B3E58(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839ADF00U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B3EE0
extern "C" void sub_830B3EE0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839ADF10U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B42F0
extern "C" void sub_830B42F0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839ADF30U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B55A0
extern "C" void sub_830B55A0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE680U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830B55C0
extern "C" void sub_830B55C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE660U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830B55E0
extern "C" void sub_830B55E0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE6E0U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830B5600
extern "C" void sub_830B5600(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE670U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830B5620
extern "C" void sub_830B5620(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE6D0U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830B5660
extern "C" void sub_830B5660(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE6C0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830B5680
extern "C" void sub_830B5680(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE690U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830B56A0
extern "C" void sub_830B56A0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE6F0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830B56C0
extern "C" void sub_830B56C0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AE710U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B56F0
extern "C" void sub_830B56F0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839AE720U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B5738
extern "C" void sub_830B5738(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AE700U, v0_value);
    (void)(((void)(sw_lfs(v0_value.u32[3]))));
  }
}
// Guest address 0x830B57C0
extern "C" void sub_830B57C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE820U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830B57E0
extern "C" void sub_830B57E0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE790U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830B5800
extern "C" void sub_830B5800(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE770U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830B5820
extern "C" void sub_830B5820(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE920U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830B5840
extern "C" void sub_830B5840(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE780U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830B5860
extern "C" void sub_830B5860(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE8A0U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830B5880
extern "C" void sub_830B5880(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE750U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830B58A0
extern "C" void sub_830B58A0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE880U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830B58C0
extern "C" void sub_830B58C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE7D0U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830B58E0
extern "C" void sub_830B58E0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE960U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830B5900
extern "C" void sub_830B5900(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AEA30U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B5930
extern "C" void sub_830B5930(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839AEA40U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B5978
extern "C" void sub_830B5978(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AE990U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B59C0
extern "C" void sub_830B59C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE760U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830B59E0
extern "C" void sub_830B59E0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AE7E0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830B6CC0
extern "C" void sub_830B6CC0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEBD0U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830B6CE0
extern "C" void sub_830B6CE0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEB60U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830B6D00
extern "C" void sub_830B6D00(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEB40U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830B6D20
extern "C" void sub_830B6D20(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AECF0U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830B6D40
extern "C" void sub_830B6D40(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEB50U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830B6D60
extern "C" void sub_830B6D60(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEC70U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830B6D80
extern "C" void sub_830B6D80(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEB20U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830B6DA0
extern "C" void sub_830B6DA0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEC40U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830B6DC0
extern "C" void sub_830B6DC0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEB90U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830B6DE0
extern "C" void sub_830B6DE0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AED50U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830B6E00
extern "C" void sub_830B6E00(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AEE40U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B6E30
extern "C" void sub_830B6E30(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839AEE60U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B6E78
extern "C" void sub_830B6E78(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AED90U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B6EC0
extern "C" void sub_830B6EC0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEB30U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830B6EE0
extern "C" void sub_830B6EE0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEBA0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830B9060
extern "C" void sub_830B9060(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF70U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830B9080
extern "C" void sub_830B9080(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF40U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830B90A0
extern "C" void sub_830B90A0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF20U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830B90C0
extern "C" void sub_830B90C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEFA0U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830B90E0
extern "C" void sub_830B90E0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF30U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830B9100
extern "C" void sub_830B9100(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF90U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830B9120
extern "C" void sub_830B9120(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF00U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830B9140
extern "C" void sub_830B9140(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF80U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830B9160
extern "C" void sub_830B9160(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF50U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830B9180
extern "C" void sub_830B9180(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEFB0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830B91A0
extern "C" void sub_830B91A0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AEFD0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B91D0
extern "C" void sub_830B91D0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839AEFE0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B9218
extern "C" void sub_830B9218(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AEFC0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B9260
extern "C" void sub_830B9260(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF10U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830B9280
extern "C" void sub_830B9280(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AEF60U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830B92A0
extern "C" void sub_830B92A0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF080U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830B9360
extern "C" void sub_830B9360(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF000U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830B9380
extern "C" void sub_830B9380(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF0B0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830B93A0
extern "C" void sub_830B93A0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF050U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830B93C0
extern "C" void sub_830B93C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF130U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830B93E0
extern "C" void sub_830B93E0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AF170U, v0_v);
  }
}
// Guest address 0x830B9410
extern "C" void sub_830B9410(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839AF180U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B9458
extern "C" void sub_830B9458(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AF140U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830B94A0
extern "C" void sub_830B94A0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF010U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830B94C0
extern "C" void sub_830B94C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF060U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C6010
extern "C" void sub_830C6010(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF250U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830C6030
extern "C" void sub_830C6030(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF220U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830C6050
extern "C" void sub_830C6050(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF200U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830C6070
extern "C" void sub_830C6070(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF280U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830C6090
extern "C" void sub_830C6090(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF210U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830C60B0
extern "C" void sub_830C60B0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF270U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830C60D0
extern "C" void sub_830C60D0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF1E0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830C60F0
extern "C" void sub_830C60F0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF260U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830C6110
extern "C" void sub_830C6110(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF230U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830C6130
extern "C" void sub_830C6130(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF290U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C6150
extern "C" void sub_830C6150(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AF2B0U, v0_v);
  }
}
// Guest address 0x830C6180
extern "C" void sub_830C6180(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839AF2C0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C61C8
extern "C" void sub_830C61C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AF2A0U, v0_value);
  }
}
// Guest address 0x830C6210
extern "C" void sub_830C6210(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF1F0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830C6230
extern "C" void sub_830C6230(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF240U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C62C0
extern "C" void sub_830C62C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF5C0U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830C62E0
extern "C" void sub_830C62E0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF310U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830C6300
extern "C" void sub_830C6300(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF2F0U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830C6320
extern "C" void sub_830C6320(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF600U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830C6340
extern "C" void sub_830C6340(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF300U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830C6360
extern "C" void sub_830C6360(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF5F0U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830C6380
extern "C" void sub_830C6380(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF2D0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830C63A0
extern "C" void sub_830C63A0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF5E0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830C63C0
extern "C" void sub_830C63C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF320U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830C63E0
extern "C" void sub_830C63E0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF610U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C6400
extern "C" void sub_830C6400(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AF640U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C6430
extern "C" void sub_830C6430(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839AF650U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C6478
extern "C" void sub_830C6478(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AF620U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C64C0
extern "C" void sub_830C64C0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF2E0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830C64E0
extern "C" void sub_830C64E0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF470U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C66A8
extern "C" void sub_830C66A8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF900U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830C66C8
extern "C" void sub_830C66C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF8D0U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830C67E8
extern "C" void sub_830C67E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AF960U, v0_v);
    (void)(((uint32_t)0x10ULL));
  }
}
// Guest address 0x830C6818
extern "C" void sub_830C6818(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839AF970U, v0_v);
    (void)(((uint32_t)0x10ULL));
  }
}
// Guest address 0x830C6860
extern "C" void sub_830C6860(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)0x1F1F1F0FULL)));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)0x1F1F1F0EULL)));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)0x1F1F1F0DULL)));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0x1F1F1F0CULL)));
    sw_stvx(base, 0x839AF950U, v0_v);
  }
}
// Guest address 0x830C68A8
extern "C" void sub_830C68A8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF8A0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830C68C8
extern "C" void sub_830C68C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF8F0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C68E8
extern "C" void sub_830C68E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF9F0U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830C6908
extern "C" void sub_830C6908(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF9C0U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830C6928
extern "C" void sub_830C6928(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF9A0U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830C6948
extern "C" void sub_830C6948(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFA20U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830C6968
extern "C" void sub_830C6968(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF9B0U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830C6988
extern "C" void sub_830C6988(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFA10U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830C69A8
extern "C" void sub_830C69A8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF980U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830C69C8
extern "C" void sub_830C69C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFA00U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830C69E8
extern "C" void sub_830C69E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    uint32_t v0_s = ((uint32_t)(0x821F8770U));
    uint32_t v1_d = ((uint32_t)(0x839AF9D0U));
    sw_stvx(base, v1_d, sw_lvx(base, v0_s));
  }
}
// Guest address 0x830C6A08
extern "C" void sub_830C6A08(PPCContext& __restrict ctx, uint8_t* base) {
  {
    uint32_t v0_s = ((uint32_t)(0x821F8780U));
    uint32_t v1_d = ((uint32_t)(0x839AFA30U));
    sw_stvx(base, v1_d, sw_lvx(base, v0_s));
  }
}
// Guest address 0x830C6A28
extern "C" void sub_830C6A28(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AFA50U, v0_v);
  }
}
// Guest address 0x830C6A58
extern "C" void sub_830C6A58(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0CULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0DULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0EULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0FULL)));
    sw_stvx(base, 0x839AFA60U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C6AA0
extern "C" void sub_830C6AA0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AFA40U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C6AE8
extern "C" void sub_830C6AE8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF990U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830C6B08
extern "C" void sub_830C6B08(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AF9E0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C6B28
extern "C" void sub_830C6B28(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFAE0U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830C6B48
extern "C" void sub_830C6B48(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFAB0U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830C6B68
extern "C" void sub_830C6B68(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFA90U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830C6B88
extern "C" void sub_830C6B88(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFB50U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830C6BA8
extern "C" void sub_830C6BA8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFAA0U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830C6BC8
extern "C" void sub_830C6BC8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFB00U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830C6BE8
extern "C" void sub_830C6BE8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFA70U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830C6C08
extern "C" void sub_830C6C08(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFAF0U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830C6C28
extern "C" void sub_830C6C28(PPCContext& __restrict ctx, uint8_t* base) {
  {
    uint32_t v0_s = ((uint32_t)(0x821F8770U));
    uint32_t v1_d = ((uint32_t)(0x839AFAC0U));
    sw_stvx(base, v1_d, sw_lvx(base, v0_s));
  }
}
// Guest address 0x830C6C48
extern "C" void sub_830C6C48(PPCContext& __restrict ctx, uint8_t* base) {
  {
    uint32_t v0_s = ((uint32_t)(0x821F8780U));
    uint32_t v1_d = ((uint32_t)(0x839AFB60U));
    sw_stvx(base, v1_d, sw_lvx(base, v0_s));
  }
}
// Guest address 0x830C6C68
extern "C" void sub_830C6C68(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AFB80U, v0_v);
  }
}
// Guest address 0x830C6C98
extern "C" void sub_830C6C98(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0CULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0DULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0EULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0FULL)));
    sw_stvx(base, 0x839AFB90U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C6CE0
extern "C" void sub_830C6CE0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AFB70U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C6D28
extern "C" void sub_830C6D28(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFA80U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830C6D48
extern "C" void sub_830C6D48(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFAD0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C6D78
extern "C" void sub_830C6D78(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFC90U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830C6D98
extern "C" void sub_830C6D98(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFC10U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830C6DB8
extern "C" void sub_830C6DB8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFBF0U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830C6DD8
extern "C" void sub_830C6DD8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFD90U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830C6DF8
extern "C" void sub_830C6DF8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFC00U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830C6E18
extern "C" void sub_830C6E18(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFD10U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830C6EB8
extern "C" void sub_830C6EB8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839AFEF0U, v0_value);
    (void)(((void)(((uint32_t)0x10ULL))));
  }
}
// Guest address 0x830C6EE8
extern "C" void sub_830C6EE8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839AFF20U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C6F30
extern "C" void sub_830C6F30(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839AFE00U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C6F78
extern "C" void sub_830C6F78(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFBE0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830C6F98
extern "C" void sub_830C6F98(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFC70U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C9428
extern "C" void sub_830C9428(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0030U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830C9448
extern "C" void sub_830C9448(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0000U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830C9468
extern "C" void sub_830C9468(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFFE0U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830C9488
extern "C" void sub_830C9488(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B01B0U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830C94A8
extern "C" void sub_830C94A8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFFF0U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830C94C8
extern "C" void sub_830C94C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B01A0U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830C94E8
extern "C" void sub_830C94E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFFC0U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830C9508
extern "C" void sub_830C9508(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0190U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830C9528
extern "C" void sub_830C9528(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0010U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830C9548
extern "C" void sub_830C9548(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B01C0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C9568
extern "C" void sub_830C9568(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_v{};
    (v0_v.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_v.u32[0] = (uint32_t)(((uint32_t)0xFFFFFFFFULL)));
    sw_stvx(base, 0x839B01E0U, v0_v);
  }
}
// Guest address 0x830C9598
extern "C" void sub_830C9598(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0CULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0DULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0EULL)));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)0x1F1F1F0FULL)));
    sw_stvx(base, 0x839B01F0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C95E0
extern "C" void sub_830C95E0(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839B01D0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C9628
extern "C" void sub_830C9628(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839AFFD0U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830C9648
extern "C" void sub_830C9648(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0020U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C9748
extern "C" void sub_830C9748(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0270U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830C9768
extern "C" void sub_830C9768(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0240U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830C9788
extern "C" void sub_830C9788(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0220U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830C97A8
extern "C" void sub_830C97A8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B02A0U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830C97C8
extern "C" void sub_830C97C8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0230U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830C97E8
extern "C" void sub_830C97E8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0290U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830C9888
extern "C" void sub_830C9888(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    (void)(((uint32_t)0x10ULL));
    sw_stvx(base, 0x839B02D0U, v0_value);
  }
}
// Guest address 0x830C98B8
extern "C" void sub_830C98B8(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    sw_stvx(base, 0x839B02E0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C9900
extern "C" void sub_830C9900(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    sw_stvx(base, 0x839B02C0U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C9948
extern "C" void sub_830C9948(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0210U, sw_lvx(base, 0x820935F0U));
  }
}
// Guest address 0x830C9968
extern "C" void sub_830C9968(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0260U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C9A38
extern "C" void sub_830C9A38(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0550U, sw_lvx(base, 0x821F8550U));
  }
}
// Guest address 0x830C9A58
extern "C" void sub_830C9A58(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0440U, sw_lvx(base, 0x821F8710U));
  }
}
// Guest address 0x830C9A78
extern "C" void sub_830C9A78(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0420U, sw_lvx(base, 0x821F8720U));
  }
}
// Guest address 0x830C9A98
extern "C" void sub_830C9A98(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0830U, sw_lvx(base, 0x821F8730U));
  }
}
// Guest address 0x830C9AB8
extern "C" void sub_830C9AB8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0430U, sw_lvx(base, 0x82060930U));
  }
}
// Guest address 0x830C9AD8
extern "C" void sub_830C9AD8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0690U, sw_lvx(base, 0x821F8740U));
  }
}
// Guest address 0x830C9AF8
extern "C" void sub_830C9AF8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0400U, sw_lvx(base, 0x821F8750U));
  }
}
// Guest address 0x830C9B18
extern "C" void sub_830C9B18(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B0630U, sw_lvx(base, 0x821F8760U));
  }
}
// Guest address 0x830C9B38
extern "C" void sub_830C9B38(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B04B0U, sw_lvx(base, 0x821F8770U));
  }
}
// Guest address 0x830C9B58
extern "C" void sub_830C9B58(PPCContext& __restrict ctx, uint8_t* base) {
  {
    sw_stvx(base, 0x839B08E0U, sw_lvx(base, 0x821F8780U));
  }
}
// Guest address 0x830C9B78
extern "C" void sub_830C9B78(PPCContext& __restrict ctx, uint8_t* base) {
  const uint64_t sp0 = ctx.r1.u64;
  const uint32_t fp = (uint32_t)sp0 - 0u;  // r1 inside the body; frame objects live at fp+off
  {
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)0x0ULL)))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + -16))) + (uint32_t)(((int32_t)0x3ULL)) * 4u)), (uint32_t)(uint32_t)(((uint32_t)(((int32_t)(0 - (uint32_t)(((int32_t)0x1ULL))))))));
    sw_stvx(base, 0x839B0A60U, sw_lvx(base, ((uint32_t)(fp + -16))));
  }
}
// Guest address 0x830C9BA8
extern "C" void sub_830C9BA8(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    double v1_probe = sw_lfs(v0_value.u32[3]);
    sw_stvx(base, 0x839B0A90U, v0_value);
  }
}
// Guest address 0x830C9BF0
extern "C" void sub_830C9BF0(PPCContext& __restrict ctx, uint8_t* base) {
  {
    PPCVRegister v0_value{};
    (v0_value.u32[3] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0FULL)))));
    (v0_value.u32[2] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0EULL)))));
    (v0_value.u32[1] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0DULL)))));
    (v0_value.u32[0] = (uint32_t)(((uint32_t)(((int32_t)0x1F1F1F0CULL)))));
    double v1_probe = sw_lfs(v0_value.u32[3]);
    sw_stvx(base, 0x839B0940U, v0_value);
  }
}
// Guest address 0x830D6248
extern "C" void sub_830D6248(PPCContext& __restrict ctx, uint8_t* base) {
#pragma clang fp contract(off)
  ctx.fpscr.DisableFlushMode();
  const uint64_t sp0 = ctx.r1.u64, lr0 = ctx.lr;
  ctx.r1.u32 = (uint32_t)sp0 - 112u;  // original frame: stwu r1,-112(r1)
  REX_STORE_U32(ctx.r1.u32, (uint32_t)sp0);  // back chain
  const uint32_t fp = (uint32_t)sp0 - 112u;  // r1 inside the body; frame objects live at fp+off
  {
    double v0_a = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x2CULL)))))));
    double v1_b = sw_lfs(REX_LOAD_U32((((uint32_t)((0x820A07E0U) + (uint32_t)(((int32_t)0x28ULL)))))));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x0ULL)) * 4u)), sw_stfs(v0_a));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x1ULL)) * 4u)), sw_stfs(v0_a));
    REX_STORE_U32(((uint32_t)((((uint32_t)(fp + 80))) + (uint32_t)(((int32_t)0x2ULL)) * 4u)), sw_stfs(v1_b));
    (void)(({ uint32_t _c1 = 0x839B08A4U; uint32_t _c2 = ((uint32_t)(fp + 80)); ctx.r3.u64 = (uint64_t)_c1; ctx.r4.u64 = (uint64_t)_c2; ctx.lr = 0x830D6280u; sub_823177E0(ctx, base); ctx.fpscr.DisableFlushMode(); (void)0; }));
  }
  ctx.r1.u64 = sp0; ctx.lr = lr0;
}
