// Instructions a title's executables use and the pinned recompiler has no
// case for: it knows what Modern Warfare 2 and 3 have. The recompiler's
// configuration replaces each one by a call here and steps over it
// (config/COD4.toml, config/AW.toml and config/BO3.toml, [[midasm_hook]]). Adding the cases to
// patches/xenonrecomp-mw2.patch instead would change what every title's game
// library says it was built against (cmake/game_abi.cmake), and the published
// apps would refuse the game code players have already built.
//
// The recompiler declares a hook with its registers as the parameters' names,
// so an instruction whose result goes where an operand came from has a form
// of its own, with that register once.
//
// Compiled into the recompiled code's own target (CMakeLists.txt), so that
// the calls are bound inside the game library where that is a file of its
// own; in a folder of its own for that, since every source at the top of
// runtime/ is the runtime's.
#include <ppc_context.h>

#if defined(COD4_TITLE)
// Call of Duty 4: two AltiVec instructions of which the recompiler has only
// the VMX128 forms.


// vandc vD,vA,vB: vA & ~vB, as the recompiler writes vandc128.
void PpcVandc(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    simde_mm_store_si128((simde__m128i*)d.u8,
                         simde_mm_andnot_si128(simde_mm_load_si128((simde__m128i*)b.u8),
                                               simde_mm_load_si128((simde__m128i*)a.u8)));
}

// vandc vD,vD,vB
void PpcVandcInPlace(PPCVRegister& d, PPCVRegister& b) { PpcVandc(d, d, b); }

// vctuxs vD,vD,0: each float to an unsigned word, saturated, with no scale
// (every use in the two executables is in place with a zero shift), as the
// recompiler writes vcfpuxws128.
void PpcVctuxsInPlace(PPCVRegister& d)
{
    simde_mm_store_si128((simde__m128i*)d.u32, simde_mm_vctuxs(simde_mm_load_ps(d.f32)));
}

#elif defined(PPC_EXTRA_GENERAL)
// The general set, for a title brought up since: each instruction below in
// every form a configuration may name (one register for two operands, or for
// all three), so that tools/extra_instructions.py writes a title's hooks with
// no function to add for a form its code happens to have. Such a title's
// build defines PPC_EXTRA_GENERAL (CMakeLists.txt, MW2_EXTRA_GENERAL) and the
// tool has its name in GENERAL.
//
// Integer AltiVec the titles above have only as VMX128 or not at all (the
// XDK's WMV decoder has most of them), the branches on a comparison's summary
// bit, cror and crorc (the C runtime's), mfctr, the cr6 of vcmpgtuh. (whose
// comparison the recompiler writes without it: a hook after it sets it), and
// three kinds of vupkd3d128, where the recompiler writes a trap and reports
// nothing.
//
// A vector register holds its sixteen bytes in reverse, as the recompiler's
// own code keeps them, so what works element by element is the host's
// instruction of the same width, and what packs two vectors takes them in the
// other order. Every hook reads its operands before it writes its result:
// one register may stand for two of them.

namespace
{
    simde__m128i Load(const PPCVRegister& v) { return simde_mm_load_si128((const simde__m128i*)v.u8); }
    void Store(PPCVRegister& v, simde__m128i value) { simde_mm_store_si128((simde__m128i*)v.u8, value); }
}

// The forms of an instruction whose operands share a register, each register
// once: `_aab` is d = a, `_aba` d = b, `_abb` a = b, `_aaa` all three
// (tools/extra_instructions.py, forms).
#define PPC_SHARED_FORMS(name, Register) \
    void name##_aab(Register& d, Register& b) { name(d, d, b); } \
    void name##_aba(Register& d, Register& a) { name(d, a, d); } \
    void name##_abb(Register& d, Register& a) { name(d, a, a); } \
    void name##_aaa(Register& d) { name(d, d, d); }
#define PPC_SHARED_FORMS_CR6(name) \
    void name##_aab(PPCVRegister& d, PPCVRegister& b, PPCCRRegister& cr6) { name(d, d, b, cr6); } \
    void name##_aba(PPCVRegister& d, PPCVRegister& a, PPCCRRegister& cr6) { name(d, a, d, cr6); } \
    void name##_abb(PPCVRegister& d, PPCVRegister& a, PPCCRRegister& cr6) { name(d, a, a, cr6); } \
    void name##_aaa(PPCVRegister& d, PPCCRRegister& cr6) { name(d, d, d, cr6); }

// vmaxsh and vminsh vD,vA,vB: the greater and the smaller of each pair of
// signed halfwords.
void PpcVmaxsh(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_max_epi16(Load(a), Load(b))); }
void PpcVminsh(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_min_epi16(Load(a), Load(b))); }
PPC_SHARED_FORMS(PpcVmaxsh, PPCVRegister)
PPC_SHARED_FORMS(PpcVminsh, PPCVRegister)

// vandc vD,vA,vB: vA and not vB.
void PpcVandc(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_andnot_si128(Load(b), Load(a))); }
PPC_SHARED_FORMS(PpcVandc, PPCVRegister)

// vaddsbs and vsubsbs vD,vA,vB: signed bytes added and subtracted, saturated;
// vsububm: bytes subtracted, wrapping.
void PpcVaddsbs(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_adds_epi8(Load(a), Load(b))); }
void PpcVsubsbs(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_subs_epi8(Load(a), Load(b))); }
void PpcVsububm(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_sub_epi8(Load(a), Load(b))); }
PPC_SHARED_FORMS(PpcVaddsbs, PPCVRegister)
PPC_SHARED_FORMS(PpcVsubsbs, PPCVRegister)
PPC_SHARED_FORMS(PpcVsububm, PPCVRegister)

// vaddsws vD,vA,vB: signed words added, saturated. The host has no such
// instruction at this width.
void PpcVaddsws(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    for (int i = 0; i < 4; i++)
    {
        const int64_t sum = int64_t(a.s32[i]) + int64_t(b.s32[i]);
        d.s32[i] = sum > INT32_MAX ? INT32_MAX : sum < INT32_MIN ? INT32_MIN : int32_t(sum);
    }
}
PPC_SHARED_FORMS(PpcVaddsws, PPCVRegister)

// vcmpgtsh vD,vA,vB: all ones in each halfword where vA's is the greater,
// signed. vcmpgtsh. and vcmpgtsw. (words): and cr6 says whether every element
// was greater (lt) or none was (eq), as the recompiler sets it for the
// compares it has.
void PpcVcmpgtsh(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_cmpgt_epi16(Load(a), Load(b))); }
void PpcVcmpgtshRc(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b, PPCCRRegister& cr6)
{
    PpcVcmpgtsh(d, a, b);
    cr6.setFromMask(Load(d), 0xFFFF);
}
void PpcVcmpgtswRc(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b, PPCCRRegister& cr6)
{
    Store(d, simde_mm_cmpgt_epi32(Load(a), Load(b)));
    cr6.setFromMask(Load(d), 0xFFFF);
}
PPC_SHARED_FORMS(PpcVcmpgtsh, PPCVRegister)
PPC_SHARED_FORMS_CR6(PpcVcmpgtshRc)
PPC_SHARED_FORMS_CR6(PpcVcmpgtswRc)

// vcmpgtuh., which the recompiler has without its cr6: the hook follows the
// instruction and sets it from the result.
void PpcRecordCr6(PPCVRegister& result, PPCCRRegister& cr6) { cr6.setFromMask(Load(result), 0xFFFF); }

// vpkswus vD,vA,vB: signed words to unsigned halfwords, saturated (a negative
// one is zero), vA's before vB's. vpkuhus: unsigned halfwords to bytes; the
// host's pack takes its input as signed, so each is brought under the limit
// first.
void PpcVpkswus(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_packus_epi32(Load(b), Load(a))); }
void PpcVpkuhus(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    const simde__m128i limit = simde_mm_set1_epi16(0xFF);
    Store(d, simde_mm_packus_epi16(simde_mm_min_epu16(Load(b), limit), simde_mm_min_epu16(Load(a), limit)));
}
PPC_SHARED_FORMS(PpcVpkswus, PPCVRegister)
PPC_SHARED_FORMS(PpcVpkuhus, PPCVRegister)

// vrlh vD,vA,vB: each halfword of vA turned left by the low four bits of
// vB's. vsrb and vsrab: each byte moved right by the low three bits of vB's,
// zeros coming in (vsrb) or the sign (vsrab).
void PpcVrlh(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    for (int i = 0; i < 8; i++)
    {
        const uint16_t value = a.u16[i];
        const unsigned count = b.u16[i] & 15;
        d.u16[i] = uint16_t((value << count) | (value >> ((16 - count) & 15)));
    }
}
void PpcVsrb(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    for (int i = 0; i < 16; i++) d.u8[i] = uint8_t(a.u8[i] >> (b.u8[i] & 7));
}
void PpcVsrab(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    for (int i = 0; i < 16; i++) d.s8[i] = int8_t(a.s8[i] >> (b.u8[i] & 7));
}
PPC_SHARED_FORMS(PpcVrlh, PPCVRegister)
PPC_SHARED_FORMS(PpcVsrb, PPCVRegister)
PPC_SHARED_FORMS(PpcVsrab, PPCVRegister)

// vctuxs vD,vB,0: each float to an unsigned word, towards zero, saturated
// (below zero and a NaN are 0, 2^32 and above 0xFFFFFFFF), with no scale:
// the tool refuses another.
void PpcVctuxs(PPCVRegister& d, PPCVRegister& b)
{
    for (int i = 0; i < 4; i++)
    {
        const float value = b.f32[i];
        d.u32[i] = !(value > 0.0f) ? 0u : value >= 4294967296.0f ? 0xFFFFFFFFu : uint32_t(value);
    }
}
void PpcVctuxs_aa(PPCVRegister& d) { PpcVctuxs(d, d); }

// vrfip vD,vB: each float rounded up to a whole number. The console's vector
// unit takes a denormal for zero (its non-Java mode), which the recompiler
// has the host do for its own vector code by a mode a hook is not told of:
// here by hand, the sign kept.
void PpcVrfip(PPCVRegister& d, PPCVRegister& b)
{
    const simde__m128 value = simde_mm_load_ps(b.f32);
    const simde__m128 sign = simde_mm_castsi128_ps(simde_mm_set1_epi32(int32_t(0x80000000u)));
    const simde__m128 tiny = simde_mm_cmplt_ps(simde_mm_andnot_ps(sign, value), simde_mm_set1_ps(1.17549435e-38f));
    const simde__m128 flushed = simde_mm_or_ps(simde_mm_andnot_ps(tiny, value), simde_mm_and_ps(tiny, simde_mm_and_ps(value, sign)));
    simde_mm_store_ps(d.f32, simde_mm_round_ps(flushed, SIMDE_MM_FROUND_TO_POS_INF | SIMDE_MM_FROUND_NO_EXC));
}
void PpcVrfip_aa(PPCVRegister& d) { PpcVrfip(d, d); }

// mulhd rD,rA,rB: the high 64 bits of the signed 128-bit product.
void PpcMulhd(PPCRegister& d, PPCRegister& a, PPCRegister& b)
{
    d.s64 = int64_t((__int128(a.s64) * __int128(b.s64)) >> 64);
}
PPC_SHARED_FORMS(PpcMulhd, PPCRegister)

// mfctr rD: the count register.
void PpcMfctr(PPCRegister& d, PPCRegister& ctr) { d.u64 = ctr.u64; }

// bdnzt bit,target: the count goes down by one, and the branch is taken while
// it is not zero and the field's bit is set.
#define PPC_BDNZT(BIT) \
    bool PpcBdnzt_##BIT(PPCRegister& ctr, PPCCRRegister& cr) { --ctr.u64; return ctr.u32 != 0 && cr.BIT; }
PPC_BDNZT(lt)
PPC_BDNZT(gt)
PPC_BDNZT(eq)
PPC_BDNZT(so)

// vupkd3d128 vD,vB,12, 16 and 20: the packed vertex formats of two half
// floats, of four signed shorts and of four half floats, for which the
// recompiler writes a trap without a word (the tool finds them in the image).
// The halves are the last two (four) halfwords of vB, and two give
// (x, y, 0, 1); as D3D's own conversion on this console has it, an exponent
// of all ones is a number like any other, not an infinity. The shorts are the
// last four halfwords, each added to the bits of 3.0 as the recompiler does
// for the kind of two: the caller's multiply-add makes -1 to 1 of them. What
// is read is read before the first float is stored, so vD may be vB.
namespace
{
    float HalfToFloat(uint16_t half)
    {
        uint32_t mantissa = half & 0x3FF, exponent = (half >> 10) & 0x1F;
        if (exponent == 0)
        {
            if (mantissa == 0) return (half & 0x8000) ? -0.0f : 0.0f;
            exponent = 1;
            while (!(mantissa & 0x400)) { mantissa <<= 1; exponent--; }
            mantissa &= 0x3FF;
        }
        const uint32_t bits = (uint32_t(half & 0x8000) << 16) | ((exponent + 112) << 23) | (mantissa << 13);
        float value;
        __builtin_memcpy(&value, &bits, sizeof value);
        return value;
    }
}
void PpcVupkd3dHalf2(PPCVRegister& d, PPCVRegister& b)
{
    const float x = HalfToFloat(b.u16[1]), y = HalfToFloat(b.u16[0]);
    d.f32[3] = x; d.f32[2] = y; d.f32[1] = 0.0f; d.f32[0] = 1.0f;
}
void PpcVupkd3dHalf4(PPCVRegister& d, PPCVRegister& b)
{
    const uint16_t halves[4] = { b.u16[0], b.u16[1], b.u16[2], b.u16[3] };
    for (int i = 0; i < 4; i++) d.f32[i] = HalfToFloat(halves[i]);
}
void PpcVupkd3dShort4(PPCVRegister& d, PPCVRegister& b)
{
    const int16_t shorts[4] = { b.s16[0], b.s16[1], b.s16[2], b.s16[3] };
    for (int i = 0; i < 4; i++) d.u32[i] = 0x40400000u + uint32_t(int32_t(shorts[i]));
}
void PpcVupkd3dHalf2_aa(PPCVRegister& d) { PpcVupkd3dHalf2(d, d); }
void PpcVupkd3dHalf4_aa(PPCVRegister& d) { PpcVupkd3dHalf4(d, d); }
void PpcVupkd3dShort4_aa(PPCVRegister& d) { PpcVupkd3dShort4(d, d); }

// bso, bns and bsolr: a branch on a comparison's summary bit, which after a
// floating comparison says that one of the two was not a number. One hook
// for the three: the configuration says where each goes with the bit set and
// without it.
bool PpcCrSummary(PPCCRRegister& cr) { return cr.so != 0; }

// cror and crorc: one bit of the condition register from two others, the
// second taken as it is (cror) or turned over (crorc). The bits are in the
// hook's name, result first, and the fields they are of its registers, each
// field another. The three the C runtime of XDK 3424 has; another is a line
// here.
#define PPC_CROR(D, A, B) \
    void PpcCror_##D##_##A##_##B(PPCCRRegister& d, PPCCRRegister& a, PPCCRRegister& b) { d.D = uint8_t((a.A | b.B) != 0); }
#define PPC_CRORC(D, A, B) \
    void PpcCrorc_##D##_##A##_##B(PPCCRRegister& d, PPCCRRegister& a, PPCCRRegister& b) { d.D = uint8_t(a.A != 0 || b.B == 0); }
PPC_CROR(eq, lt, eq)
PPC_CROR(eq, gt, eq)
PPC_CRORC(eq, eq, lt)


#elif defined(AW_TITLE) || defined(BO3_TITLE) || defined(BO1_TITLE)
// (Black Ops uses three of them: lvehx, bdnzt and vaddsws; config/BO1.toml.)
// Advanced Warfare, and Black Ops III with six more (at the end): twelve instructions, most of them integer AltiVec
// (config/AW.toml lists how many of each; tools/extra_instructions.py wrote
// the hooks). A vector register holds its sixteen bytes in reverse, as the
// recompiler's own code keeps them, so what works element by element is the
// host's instruction of the same width, and what packs two vectors takes them
// in the other order.

// Where guest memory starts (runtime/guest_memory.cpp): a hook is given
// registers and nothing else.
extern "C" uint8_t* mw2_guest_base();

namespace
{
    simde__m128i Load(const PPCVRegister& v) { return simde_mm_load_si128((const simde__m128i*)v.u8); }
    void Store(PPCVRegister& v, simde__m128i value) { simde_mm_store_si128((simde__m128i*)v.u8, value); }
}

// vminsw vD,vA,vB: the smaller of each pair of signed words.
void PpcVminsw(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_min_epi32(Load(a), Load(b))); }
// vminsw vD,vA,vA, which is a move.
void PpcVminsw_abb(PPCVRegister& d, PPCVRegister& a) { Store(d, Load(a)); }

// vminuh and vmaxuh vD,vA,vB: of each pair of unsigned halfwords.
void PpcVminuh(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_min_epu16(Load(a), Load(b))); }
void PpcVmaxuh(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_max_epu16(Load(a), Load(b))); }

// vsububm and vsubuwm vD,vA,vB: vA - vB in bytes and in words, wrapping.
void PpcVsububm(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_sub_epi8(Load(a), Load(b))); }
void PpcVsubuwm(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_sub_epi32(Load(a), Load(b))); }

// vcmpgtsb vD,vA,vB: all ones in each byte where vA's is the greater, signed.
// None of the six sets cr6 (the tool refuses the form that does).
void PpcVcmpgtsb(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_cmpgt_epi8(Load(a), Load(b))); }

// vaddsws vD,vA,vB: signed words added, saturated. The host has no such
// instruction at this width.
void PpcVaddsws(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    for (int i = 0; i < 4; i++)
    {
        const int64_t sum = int64_t(a.s32[i]) + int64_t(b.s32[i]);
        d.s32[i] = sum > INT32_MAX ? INT32_MAX : sum < INT32_MIN ? INT32_MIN : int32_t(sum);
    }
}

// vpkuhus128 and vpkuwus128 vD,vA,vA: unsigned halfwords to bytes and
// unsigned words to halfwords, saturated, vA's before vB's (here the same
// register). The host's pack takes its input as signed, so each element is
// brought under the limit first.
void PpcVpkuhus_abb(PPCVRegister& d, PPCVRegister& a)
{
    const simde__m128i limited = simde_mm_min_epu16(Load(a), simde_mm_set1_epi16(0xFF));
    Store(d, simde_mm_packus_epi16(limited, limited));
}
void PpcVpkuwus_abb(PPCVRegister& d, PPCVRegister& a)
{
    const simde__m128i limited = simde_mm_min_epu32(Load(a), simde_mm_set1_epi32(0xFFFF));
    Store(d, simde_mm_packus_epi32(limited, limited));
}
// The two with the one register for all three, as title update 17's
// multiplayer has them (8229AA60).
void PpcVpkuhus_aaa(PPCVRegister& d) { PpcVpkuhus_abb(d, d); }
void PpcVpkuwus_aaa(PPCVRegister& d) { PpcVpkuwus_abb(d, d); }

// vupkd3d128 vD,vB,12 and 20: the packed vertex formats of two and of four
// half floats, for which the recompiler writes a trap. The halves are the last
// two (four) halfwords of vB; two give (x, y, 0, 1). As D3D's own conversion on
// this console has it, an exponent of all ones is a number like any other, not
// an infinity.
namespace
{
    float HalfToFloat(uint16_t half)
    {
        uint32_t mantissa = half & 0x3FF, exponent = (half >> 10) & 0x1F;
        if (exponent == 0)
        {
            if (mantissa == 0) return (half & 0x8000) ? -0.0f : 0.0f;
            exponent = 1;
            while (!(mantissa & 0x400)) { mantissa <<= 1; exponent--; }
            mantissa &= 0x3FF;
        }
        const uint32_t bits = (uint32_t(half & 0x8000) << 16) | ((exponent + 112) << 23) | (mantissa << 13);
        float value;
        __builtin_memcpy(&value, &bits, sizeof value);
        return value;
    }
}
void PpcVupkd3dHalf2(PPCVRegister& d, PPCVRegister& b)
{
    const float x = HalfToFloat(b.u16[1]), y = HalfToFloat(b.u16[0]);
    d.f32[3] = x; d.f32[2] = y; d.f32[1] = 0.0f; d.f32[0] = 1.0f;
}
void PpcVupkd3dHalf4(PPCVRegister& d, PPCVRegister& b)
{
    for (int i = 0; i < 4; i++) d.f32[i] = HalfToFloat(b.u16[i]);
}
// The same with one register for both (title update 17's multiplayer has one,
// 82267028): the halves are read before the first float is stored over them.
void PpcVupkd3dHalf4_aa(PPCVRegister& d)
{
    const uint16_t halves[4] = { d.u16[0], d.u16[1], d.u16[2], d.u16[3] };
    for (int i = 0; i < 4; i++) d.f32[i] = HalfToFloat(halves[i]);
}

// lvehx vD,0,rB: the halfword at rB into its place in vD, the rest undefined.
// As the recompiler does for lvewx, the whole aligned vector is loaded.
void PpcLvehx(PPCVRegister& d, PPCRegister& b)
{
    Store(d, simde_mm_shuffle_epi8(simde_mm_load_si128((const simde__m128i*)(mw2_guest_base() + (b.u32 & ~0xFu))),
                                   simde_mm_load_si128((const simde__m128i*)VectorMaskL)));
}

// mulhd rD,rA,rB: the high 64 bits of the signed 128-bit product.
void PpcMulhd(PPCRegister& d, PPCRegister& a, PPCRegister& b)
{
    d.s64 = int64_t((__int128(a.s64) * __int128(b.s64)) >> 64);
}

// bdnzt eq,target: the count goes down by one, and the branch is taken while
// it is not zero and the comparison before it was equal.
bool PpcBdnzt_eq(PPCRegister& ctr, PPCCRRegister& cr)
{
    --ctr.u64;
    return ctr.u32 != 0 && cr.eq;
}

#if defined(BO3_TITLE)
// Black Ops III (config/BO3.toml, config/BO3ZM.toml): the instructions above
// in forms Advanced Warfare does not have, and eight instructions more.

// vaddsws, vsubuwm and vminsw with the result in vA's register, vaddsws in
// vB's, and vaddsws of a register with itself.
void PpcVaddsws_aab(PPCVRegister& d, PPCVRegister& b) { PpcVaddsws(d, d, b); }
void PpcVaddsws_aba(PPCVRegister& d, PPCVRegister& a) { PpcVaddsws(d, a, d); }
void PpcVaddsws_abb(PPCVRegister& d, PPCVRegister& a) { PpcVaddsws(d, a, a); }
void PpcVsubuwm_aab(PPCVRegister& d, PPCVRegister& b) { PpcVsubuwm(d, d, b); }
void PpcVminsw_aab(PPCVRegister& d, PPCVRegister& b) { PpcVminsw(d, d, b); }

// vcmpgtsw vD,vA,vB: all ones in each word where vA's is the greater, signed.
void PpcVcmpgtsw(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b) { Store(d, simde_mm_cmpgt_epi32(Load(a), Load(b))); }
void PpcVcmpgtsw_aab(PPCVRegister& d, PPCVRegister& b) { PpcVcmpgtsw(d, d, b); }
void PpcVcmpgtsw_aba(PPCVRegister& d, PPCVRegister& a) { PpcVcmpgtsw(d, a, d); }

// vcmpgtuw vD,vA,vB: the same, unsigned. The host compares signed words, and
// an unsigned order is the signed one with each top bit turned over.
void PpcVcmpgtuw(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    const simde__m128i top = simde_mm_set1_epi32(int32_t(0x80000000u));
    Store(d, simde_mm_cmpgt_epi32(simde_mm_xor_si128(Load(a), top), simde_mm_xor_si128(Load(b), top)));
}
void PpcVcmpgtuw_aba(PPCVRegister& d, PPCVRegister& a) { PpcVcmpgtuw(d, a, d); }

// vcmpgtuw. vD,vA,vB: and cr6 says whether every word was greater (lt) or
// none was (eq), as the recompiler sets it for the compares it has.
void PpcVcmpgtuwRc(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b, PPCCRRegister& cr6)
{
    PpcVcmpgtuw(d, a, b);
    cr6.setFromMask(Load(d), 0xFFFF);
}
void PpcVcmpgtuwRc_aab(PPCVRegister& d, PPCVRegister& b, PPCCRRegister& cr6) { PpcVcmpgtuwRc(d, d, b, cr6); }
void PpcVcmpgtuwRc_aba(PPCVRegister& d, PPCVRegister& a, PPCCRRegister& cr6) { PpcVcmpgtuwRc(d, a, d, cr6); }

// vnor128 vD,vA,vA, which is "not": every use has one register for both
// operands, and five of them the result's too.
void PpcVnor_abb(PPCVRegister& d, PPCVRegister& a) { Store(d, simde_mm_xor_si128(Load(a), simde_mm_set1_epi32(-1))); }
void PpcVnor_aaa(PPCVRegister& d) { PpcVnor_abb(d, d); }

// vrfip128 vD,vB: each float rounded up to a whole number, as the recompiler
// writes vrfim128 with the other direction.
void PpcVrfip(PPCVRegister& d, PPCVRegister& b)
{
    simde_mm_store_ps(d.f32, simde_mm_round_ps(simde_mm_load_ps(b.f32), SIMDE_MM_FROUND_TO_POS_INF | SIMDE_MM_FROUND_NO_EXC));
}

// vsl vD,vA,vB: the whole of vA shifted left by the count in the last three
// bits of vB (0 to 7; the definition wants every byte of vB to carry the same
// count and leaves the result open otherwise, so the last byte's is used).
// The register's sixteen bytes in reverse are the vector as one number, low
// half first.
void PpcVsl(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    const unsigned count = b.u8[0] & 7;
    const uint64_t low = a.u64[0], high = a.u64[1];
    d.u64[1] = count ? (high << count) | (low >> (64 - count)) : high;
    d.u64[0] = low << count;
}

// vavgsw vD,vA,vB: the mean of each pair of signed words, halves rounded up.
// The host has the unsigned one of bytes and halfwords only.
void PpcVavgsw(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b)
{
    for (int i = 0; i < 4; i++) d.s32[i] = int32_t((int64_t(a.s32[i]) + int64_t(b.s32[i]) + 1) >> 1);
}
void PpcVavgsw_aba(PPCVRegister& d, PPCVRegister& a) { PpcVavgsw(d, a, d); }

// stvebx vS,0,rB: the one byte of vS that lies where rB points within its
// sixteen, to that address. A register keeps the vector's bytes in reverse.
void PpcStvebx(PPCVRegister& s, PPCRegister& b)
{
    mw2_guest_base()[b.u32] = s.u8[15 - (b.u32 & 0xF)];
}
#endif

// rlwimi. and rldicl., the forms that record (title update 17's multiplayer:
// two and six places; the six are the interpreter's test of a boolean, the
// value's word moved down and compared with zero by the move itself). The
// recompiler writes the operation and no comparison, and the branch after it
// took whatever cr0 held: `if Engine.HasSpeechFeature() then` was true. The
// hook follows the instruction and sets cr0 from its result as the
// recompiler's own recording forms do: the low word, signed, against zero.
void PpcRecordCr0(PPCRegister& result, PPCCRRegister& cr, PPCXERRegister& xer)
{
    cr.compare<int32_t>(result.s32, 0, xer);
}

#endif
