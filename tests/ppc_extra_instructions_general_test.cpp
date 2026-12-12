// The general set of stepped-over instructions (runtime/recomp/ppc_extra_instructions.cpp,
// PPC_EXTRA_GENERAL: what a title brought up since takes) against what the
// instructions are defined to do: the AltiVec ones by the PowerPC vector definition, the
// branches and the condition register's by the PowerPC one, and the three
// unpacks of vupkd3d128 as Xenia's implementations have them
// (xenia/cpu/ppc/ppc_emit_altivec.cc: FLOAT16_2 reads halfwords 6 and 7 of vB
// and gives (x, y, 0, 1); FLOAT16_4 and SHORT_4 read halfwords 4 to 7, and a
// short is added to the bits of 3.0). None of them has been run on a console.
//
// As tests/ppc_extra_instructions_test.cpp: the model here is written in the
// console's terms, with no host vector instruction: a vector is sixteen bytes
// of which byte 0 is the first, its elements big-endian. A register of the
// recompiler keeps those bytes in reverse, so each case goes through
// ToRegister and FromRegister, and a hook that had an element order wrong
// fails here whatever its arithmetic.
//
// Each instruction has cases with results written out by hand from its
// definition, then a sweep of random inputs against the model, in every form
// the configuration may name (one register for two operands or for all).
#include <ppc_context.h>

#ifdef NDEBUG
#undef NDEBUG
#endif

#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <random>

#define DECLARE_FORMS(name, Register) \
    void name(Register& d, Register& a, Register& b); \
    void name##_aab(Register& d, Register& b); \
    void name##_aba(Register& d, Register& a); \
    void name##_abb(Register& d, Register& a); \
    void name##_aaa(Register& d);
#define DECLARE_FORMS_CR6(name) \
    void name(PPCVRegister& d, PPCVRegister& a, PPCVRegister& b, PPCCRRegister& cr6); \
    void name##_aab(PPCVRegister& d, PPCVRegister& b, PPCCRRegister& cr6); \
    void name##_aba(PPCVRegister& d, PPCVRegister& a, PPCCRRegister& cr6); \
    void name##_abb(PPCVRegister& d, PPCVRegister& a, PPCCRRegister& cr6); \
    void name##_aaa(PPCVRegister& d, PPCCRRegister& cr6);
DECLARE_FORMS(PpcVmaxsh, PPCVRegister)
DECLARE_FORMS(PpcVminsh, PPCVRegister)
DECLARE_FORMS(PpcVandc, PPCVRegister)
DECLARE_FORMS(PpcVaddsbs, PPCVRegister)
DECLARE_FORMS(PpcVsubsbs, PPCVRegister)
DECLARE_FORMS(PpcVsububm, PPCVRegister)
DECLARE_FORMS(PpcVaddsws, PPCVRegister)
DECLARE_FORMS(PpcVcmpgtsh, PPCVRegister)
DECLARE_FORMS_CR6(PpcVcmpgtshRc)
DECLARE_FORMS_CR6(PpcVcmpgtswRc)
DECLARE_FORMS(PpcVpkswus, PPCVRegister)
DECLARE_FORMS(PpcVpkuhus, PPCVRegister)
DECLARE_FORMS(PpcVrlh, PPCVRegister)
DECLARE_FORMS(PpcVsrb, PPCVRegister)
DECLARE_FORMS(PpcVsrab, PPCVRegister)
DECLARE_FORMS(PpcMulhd, PPCRegister)
void PpcRecordCr6(PPCVRegister& result, PPCCRRegister& cr6);
void PpcVctuxs(PPCVRegister& d, PPCVRegister& b);
void PpcVctuxs_aa(PPCVRegister& d);
void PpcVrfip(PPCVRegister& d, PPCVRegister& b);
void PpcVrfip_aa(PPCVRegister& d);
void PpcVupkd3dHalf2(PPCVRegister& d, PPCVRegister& b);
void PpcVupkd3dHalf2_aa(PPCVRegister& d);
void PpcVupkd3dHalf4(PPCVRegister& d, PPCVRegister& b);
void PpcVupkd3dHalf4_aa(PPCVRegister& d);
void PpcVupkd3dShort4(PPCVRegister& d, PPCVRegister& b);
void PpcVupkd3dShort4_aa(PPCVRegister& d);
void PpcMfctr(PPCRegister& d, PPCRegister& ctr);
bool PpcBdnzt_lt(PPCRegister& ctr, PPCCRRegister& cr);
bool PpcBdnzt_gt(PPCRegister& ctr, PPCCRRegister& cr);
bool PpcBdnzt_eq(PPCRegister& ctr, PPCCRRegister& cr);
bool PpcBdnzt_so(PPCRegister& ctr, PPCCRRegister& cr);
bool PpcCrSummary(PPCCRRegister& cr);
void PpcCror_eq_lt_eq(PPCCRRegister& d, PPCCRRegister& a, PPCCRRegister& b);
void PpcCror_eq_gt_eq(PPCCRRegister& d, PPCCRRegister& a, PPCCRRegister& b);
void PpcCrorc_eq_eq_lt(PPCCRRegister& d, PPCCRRegister& a, PPCCRRegister& b);

namespace
{
    using Bytes = std::array<uint8_t, 16>; // a vector as the console has it

    PPCVRegister ToRegister(const Bytes& guest)
    {
        PPCVRegister r;
        for (int i = 0; i < 16; i++) r.u8[15 - i] = guest[i];
        return r;
    }
    Bytes FromRegister(const PPCVRegister& r)
    {
        Bytes guest;
        for (int i = 0; i < 16; i++) guest[i] = r.u8[15 - i];
        return guest;
    }

    // Big-endian elements of a guest vector.
    uint16_t Half(const Bytes& v, int i) { return uint16_t(v[2 * i] << 8 | v[2 * i + 1]); }
    uint32_t Word(const Bytes& v, int i) { return uint32_t(Half(v, 2 * i)) << 16 | Half(v, 2 * i + 1); }
    void SetHalf(Bytes& v, int i, uint16_t x) { v[2 * i] = uint8_t(x >> 8); v[2 * i + 1] = uint8_t(x); }
    void SetWord(Bytes& v, int i, uint32_t x) { SetHalf(v, 2 * i, uint16_t(x >> 16)); SetHalf(v, 2 * i + 1, uint16_t(x)); }
    Bytes Words(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
    {
        Bytes v;
        SetWord(v, 0, a); SetWord(v, 1, b); SetWord(v, 2, c); SetWord(v, 3, d);
        return v;
    }
    Bytes Halves(std::array<uint16_t, 8> h)
    {
        Bytes v;
        for (int i = 0; i < 8; i++) SetHalf(v, i, h[i]);
        return v;
    }
    Bytes Floats(float a, float b, float c, float d)
    {
        uint32_t w[4];
        const float f[4] = {a, b, c, d};
        std::memcpy(w, f, sizeof w);
        return Words(w[0], w[1], w[2], w[3]);
    }
    float FloatOf(uint32_t bits)
    {
        float value;
        std::memcpy(&value, &bits, sizeof value);
        return value;
    }
    uint32_t BitsOf(float value)
    {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof bits);
        return bits;
    }

    // The definitions, element by element.
    Bytes ModelVmaxsh(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 8; i++) SetHalf(d, i, int16_t(Half(a, i)) > int16_t(Half(b, i)) ? Half(a, i) : Half(b, i));
        return d;
    }
    Bytes ModelVminsh(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 8; i++) SetHalf(d, i, int16_t(Half(a, i)) < int16_t(Half(b, i)) ? Half(a, i) : Half(b, i));
        return d;
    }
    Bytes ModelVandc(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 16; i++) d[i] = uint8_t(a[i] & ~b[i]);
        return d;
    }
    Bytes ModelVaddsbs(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 16; i++)
        {
            const int sum = int(int8_t(a[i])) + int(int8_t(b[i]));
            d[i] = uint8_t(sum > 127 ? 127 : sum < -128 ? -128 : sum);
        }
        return d;
    }
    Bytes ModelVsubsbs(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 16; i++)
        {
            const int difference = int(int8_t(a[i])) - int(int8_t(b[i]));
            d[i] = uint8_t(difference > 127 ? 127 : difference < -128 ? -128 : difference);
        }
        return d;
    }
    Bytes ModelVsububm(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 16; i++) d[i] = uint8_t(a[i] - b[i]);
        return d;
    }
    Bytes ModelVaddsws(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 4; i++)
        {
            const int64_t sum = int64_t(int32_t(Word(a, i))) + int64_t(int32_t(Word(b, i)));
            SetWord(d, i, uint32_t(sum > INT32_MAX ? INT32_MAX : sum < INT32_MIN ? INT32_MIN : int32_t(sum)));
        }
        return d;
    }
    Bytes ModelVcmpgtsh(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 8; i++) SetHalf(d, i, int16_t(Half(a, i)) > int16_t(Half(b, i)) ? 0xFFFF : 0);
        return d;
    }
    Bytes ModelVcmpgtsw(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 4; i++) SetWord(d, i, int32_t(Word(a, i)) > int32_t(Word(b, i)) ? 0xFFFFFFFFu : 0u);
        return d;
    }
    // The packs: vA's elements narrowed into the first half, vB's the second.
    Bytes ModelVpkswus(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        auto narrow = [](uint32_t word) { const int32_t x = int32_t(word); return uint16_t(x < 0 ? 0 : x > 0xFFFF ? 0xFFFF : x); };
        for (int i = 0; i < 4; i++)
        {
            SetHalf(d, i, narrow(Word(a, i)));
            SetHalf(d, 4 + i, narrow(Word(b, i)));
        }
        return d;
    }
    Bytes ModelVpkuhus(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 8; i++)
        {
            d[i] = Half(a, i) > 0xFF ? 0xFF : uint8_t(Half(a, i));
            d[8 + i] = Half(b, i) > 0xFF ? 0xFF : uint8_t(Half(b, i));
        }
        return d;
    }
    Bytes ModelVrlh(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 8; i++)
        {
            // Turned left one bit at a time: the top bit comes in at the bottom.
            uint16_t x = Half(a, i);
            for (int n = Half(b, i) & 15; n > 0; n--) x = uint16_t((x << 1) | (x >> 15));
            SetHalf(d, i, x);
        }
        return d;
    }
    Bytes ModelVsrb(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 16; i++) d[i] = uint8_t(a[i] >> (b[i] & 7));
        return d;
    }
    Bytes ModelVsrab(const Bytes& a, const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 16; i++)
        {
            // One bit at a time, the sign staying where it is.
            uint8_t x = a[i];
            for (int n = b[i] & 7; n > 0; n--) x = uint8_t((x >> 1) | (x & 0x80));
            d[i] = x;
        }
        return d;
    }
    // Towards zero, held at the limits; below zero and a NaN are zero.
    uint32_t ModelUnsigned(float x)
    {
        if (std::isnan(x) || x <= 0.0f) return 0;
        if (x >= 4294967296.0f) return 0xFFFFFFFFu;
        return uint32_t(std::floor(double(x)));
    }
    Bytes ModelVctuxs(const Bytes& b)
    {
        return Words(ModelUnsigned(FloatOf(Word(b, 0))), ModelUnsigned(FloatOf(Word(b, 1))),
                     ModelUnsigned(FloatOf(Word(b, 2))), ModelUnsigned(FloatOf(Word(b, 3))));
    }
    // Up to a whole number; a denormal is a zero of its sign (the console's
    // vector unit is in its non-Java mode), and so is what lies between -1
    // and 0: minus zero.
    uint32_t ModelCeiling(uint32_t bits)
    {
        const uint32_t exponent = (bits >> 23) & 0xFF, sign = bits & 0x80000000u;
        if (exponent == 0xFF) return (bits & 0x007FFFFF) ? (bits | 0x00400000) : bits;   // a NaN made quiet, an infinity
        if (exponent == 0) return sign;                                                  // zero and the denormals
        const double up = std::ceil(double(FloatOf(bits)));
        return up == 0.0 ? sign : BitsOf(float(up));
    }
    Bytes ModelVrfip(const Bytes& b)
    {
        return Words(ModelCeiling(Word(b, 0)), ModelCeiling(Word(b, 1)), ModelCeiling(Word(b, 2)), ModelCeiling(Word(b, 3)));
    }
    // A half float as D3D's conversion on the console reads it: sign, five
    // bits of exponent biased by 15, ten of mantissa, and no infinities (an
    // exponent of 31 is 2^16 times the mantissa's 1.x).
    float ModelHalf(uint16_t h)
    {
        const int exponent = (h >> 10) & 0x1F, mantissa = h & 0x3FF;
        float magnitude = 0.0f;
        const float two = 2.0f;
        auto scale = [&](float x, int power) { for (; power > 0; power--) x *= two; for (; power < 0; power++) x /= two; return x; };
        if (exponent == 0) magnitude = scale(float(mantissa), -24);              // denormal: m * 2^-10 * 2^-14
        else magnitude = scale(1.0f + float(mantissa) / 1024.0f, exponent - 15);
        return (h & 0x8000) ? -magnitude : magnitude;
    }
    Bytes ModelHalf2(const Bytes& b) { return Floats(ModelHalf(Half(b, 6)), ModelHalf(Half(b, 7)), 0.0f, 1.0f); }
    Bytes ModelHalf4(const Bytes& b)
    {
        return Floats(ModelHalf(Half(b, 4)), ModelHalf(Half(b, 5)), ModelHalf(Half(b, 6)), ModelHalf(Half(b, 7)));
    }
    // A short in the mantissa of 3.0: 3 + s * 2^-22, whose bits are 3.0's plus s.
    Bytes ModelShort4(const Bytes& b)
    {
        Bytes d;
        for (int i = 0; i < 4; i++)
        {
            const float value = float(3.0 + double(int16_t(Half(b, 4 + i))) / 4194304.0);
            SetWord(d, i, BitsOf(value));
        }
        return d;
    }

    using Hook3 = void (*)(PPCVRegister&, PPCVRegister&, PPCVRegister&);
    using Hook2 = void (*)(PPCVRegister&, PPCVRegister&);
    using Hook1 = void (*)(PPCVRegister&);
    struct Forms { Hook3 plain; Hook2 aab, aba, abb; Hook1 aaa; };
#define FORMS(name) Forms{ name, name##_aab, name##_aba, name##_abb, name##_aaa }

    Bytes Run(Hook3 hook, const Bytes& a, const Bytes& b)
    {
        PPCVRegister d = ToRegister(Bytes{}), ra = ToRegister(a), rb = ToRegister(b);
        hook(d, ra, rb);
        // An instruction leaves its operands alone.
        assert(FromRegister(ra) == a && FromRegister(rb) == b);
        return FromRegister(d);
    }
    Bytes Run(Hook2 hook, const Bytes& b)
    {
        PPCVRegister d = ToRegister(Bytes{}), rb = ToRegister(b);
        hook(d, rb);
        assert(FromRegister(rb) == b);
        return FromRegister(d);
    }
    Bytes Run(Hook1 hook, const Bytes& b)
    {
        PPCVRegister d = ToRegister(b);
        hook(d);
        return FromRegister(d);
    }

    std::mt19937_64 rng(0x20063424); // a fixed seed: the sweep is the same every run
    Bytes Random()
    {
        Bytes v;
        // One element in four an edge value, or random bytes never meet a limit.
        static const uint8_t edges[] = {0x00, 0x01, 0x7F, 0x80, 0xFF, 0xFE};
        for (int i = 0; i < 16; i += 4)
        {
            const uint64_t r = rng();
            if ((r & 3) == 0) for (int k = 0; k < 4; k++) v[i + k] = edges[(r >> (8 + 8 * k)) % 6];
            else for (int k = 0; k < 4; k++) v[i + k] = uint8_t(r >> (8 + 8 * k));
        }
        return v;
    }

    // Every form of a hook against the model: three registers, the result's
    // register one operand's (the recompiler passes it once), one register
    // for both operands, and one for all three.
    void Sweep(const Forms& forms, Bytes (*model)(const Bytes&, const Bytes&))
    {
        for (int n = 0; n < 20000; n++)
        {
            const Bytes a = Random(), b = Random();
            assert(Run(forms.plain, a, b) == model(a, b));
            PPCVRegister x = ToRegister(a), y = ToRegister(b);
            forms.aab(x, y);                                   // d = a
            assert(FromRegister(x) == model(a, b) && FromRegister(y) == b);
            x = ToRegister(a); y = ToRegister(b);
            forms.aba(y, x);                                   // d = b
            assert(FromRegister(y) == model(a, b) && FromRegister(x) == a);
            assert(Run(forms.abb, a) == model(a, a));          // a = b
            assert(Run(forms.aaa, a) == model(a, a));          // d = a = b
        }
    }

    // cr6 after a comparison that records: lt when every element was true,
    // eq when none was, the other two bits zero.
    void CheckCr6(const PPCCRRegister& cr6, const Bytes& result)
    {
        bool all = true, none = true;
        for (uint8_t byte : result) { all = all && byte == 0xFF; none = none && byte == 0x00; }
        assert(cr6.lt == (all ? 1 : 0) && cr6.eq == (none ? 1 : 0) && cr6.gt == 0 && cr6.so == 0);
    }
    PPCCRRegister Stale()
    {
        PPCCRRegister cr6;
        cr6.lt = 1; cr6.gt = 1; cr6.eq = 1; cr6.so = 1;        // what an earlier comparison left
        return cr6;
    }
    using Record3 = void (*)(PPCVRegister&, PPCVRegister&, PPCVRegister&, PPCCRRegister&);
    using Record2 = void (*)(PPCVRegister&, PPCVRegister&, PPCCRRegister&);
    using Record1 = void (*)(PPCVRegister&, PPCCRRegister&);
    void SweepRecording(Record3 plain, Record2 aab, Record2 aba, Record2 abb, Record1 aaa, Bytes (*model)(const Bytes&, const Bytes&))
    {
        for (int n = 0; n < 20000; n++)
        {
            // One pair in eight the same vector, one in eight ordered throughout:
            // random vectors are never all greater or all not.
            Bytes a = Random(), b = Random();
            if (n % 8 == 0) b = a;
            if (n % 8 == 1) for (int i = 0; i < 16; i++) { a[i] = uint8_t(0x10 | (a[i] & 0x0F)); b[i] = uint8_t(b[i] & 0x0F); }
            PPCVRegister d = ToRegister(Bytes{}), x = ToRegister(a), y = ToRegister(b);
            PPCCRRegister cr6 = Stale();
            plain(d, x, y, cr6);
            assert(FromRegister(d) == model(a, b) && FromRegister(x) == a && FromRegister(y) == b);
            CheckCr6(cr6, model(a, b));
            cr6 = Stale(); x = ToRegister(a); y = ToRegister(b);
            aab(x, y, cr6);
            assert(FromRegister(x) == model(a, b));
            CheckCr6(cr6, model(a, b));
            cr6 = Stale(); x = ToRegister(a); y = ToRegister(b);
            aba(y, x, cr6);
            assert(FromRegister(y) == model(a, b));
            CheckCr6(cr6, model(a, b));
            cr6 = Stale(); x = ToRegister(a);
            abb(d, x, cr6);
            assert(FromRegister(d) == model(a, a));
            CheckCr6(cr6, model(a, a));
            cr6 = Stale(); x = ToRegister(a);
            aaa(x, cr6);
            assert(FromRegister(x) == model(a, a));
            CheckCr6(cr6, model(a, a));
        }
    }
}

int main()
{
    // vmaxsh, vminsh: signed, so 0x8000 is the least and 0xFFFF is -1.
    {
        const Bytes a = Halves({0x0000, 0xFFFF, 0x8000, 0x7FFF, 0x1234, 0x00FF, 0xFF00, 0x0001});
        const Bytes b = Halves({0x0001, 0x0000, 0x7FFF, 0x8000, 0x1233, 0x0100, 0x00FF, 0xFFFF});
        assert((Run(PpcVmaxsh, a, b) == Halves({0x0001, 0x0000, 0x7FFF, 0x7FFF, 0x1234, 0x0100, 0x00FF, 0x0001})));
        assert((Run(PpcVminsh, a, b) == Halves({0x0000, 0xFFFF, 0x8000, 0x8000, 0x1233, 0x00FF, 0xFF00, 0xFFFF})));
    }
    Sweep(FORMS(PpcVmaxsh), ModelVmaxsh);
    Sweep(FORMS(PpcVminsh), ModelVminsh);

    // vandc: vA and not vB (not the other way round).
    assert(Run(PpcVandc, Words(0xFFFFFFFF, 0x12345678, 0x00000000, 0xF0F0F0F0), Words(0x0F0F0F0F, 0xFFFF0000, 0xFFFFFFFF, 0x00000000))
           == Words(0xF0F0F0F0, 0x00005678, 0x00000000, 0xF0F0F0F0));
    Sweep(FORMS(PpcVandc), ModelVandc);

    // vaddsbs, vsubsbs: signed bytes held at 127 and -128. 127+1, -128-1,
    // 1+1, -1+1, 64+64, -64-64 (which is -128 itself), 0, 127+127, -128-128,
    // 16+32, -16-16, 126+1, -127-1.
    assert((Run(PpcVaddsbs, Bytes{0x7F, 0x80, 0x01, 0xFF, 0x40, 0xC0, 0x00, 0x7F, 0x80, 0x10, 0xF0, 0x7E, 0x81, 0, 0, 0},
                            Bytes{0x01, 0xFF, 0x01, 0x01, 0x40, 0xC0, 0x00, 0x7F, 0x80, 0x20, 0xF0, 0x01, 0xFF, 0, 0, 0})
            == Bytes{0x7F, 0x80, 0x02, 0x00, 0x7F, 0x80, 0x00, 0x7F, 0x80, 0x30, 0xE0, 0x7F, 0x80, 0, 0, 0}));
    // 127-(-1), -128-1, 0-(-128), 0-1, 5-7, -128-(-128), 127-127, -1-1, 16-(-16).
    assert((Run(PpcVsubsbs, Bytes{0x7F, 0x80, 0x00, 0x00, 0x05, 0x80, 0x7F, 0xFF, 0x10, 0, 0, 0, 0, 0, 0, 0},
                            Bytes{0xFF, 0x01, 0x80, 0x01, 0x07, 0x80, 0x7F, 0x01, 0xF0, 0, 0, 0, 0, 0, 0, 0})
            == Bytes{0x7F, 0x80, 0x7F, 0xFF, 0xFE, 0x00, 0x00, 0xFE, 0x20, 0, 0, 0, 0, 0, 0, 0}));
    // vsububm: vA - vB, wrapping, with no borrow between bytes.
    assert((Run(PpcVsububm, Bytes{0, 1, 0x80, 0xFF, 5, 0, 0, 0, 0x10, 0, 0, 0, 0, 0, 0, 0},
                            Bytes{1, 0, 0x01, 0xFF, 7, 0, 0, 1, 0x01, 0, 0, 0, 0, 0, 0, 0xFF})
            == Bytes{0xFF, 1, 0x7F, 0, 0xFE, 0, 0, 0xFF, 0x0F, 0, 0, 0, 0, 0, 0, 0x01}));
    Sweep(FORMS(PpcVaddsbs), ModelVaddsbs);
    Sweep(FORMS(PpcVsubsbs), ModelVsubsbs);
    Sweep(FORMS(PpcVsububm), ModelVsububm);

    // vaddsws: signed words, held at the limits.
    assert(Run(PpcVaddsws, Words(0x7FFFFFFF, 0x80000000, 0x7FFFFFFF, 100), Words(1, 0xFFFFFFFF, 0x80000000, 0xFFFFFF38))
           == Words(0x7FFFFFFF, 0x80000000, 0xFFFFFFFF, 0xFFFFFF9C));
    Sweep(FORMS(PpcVaddsws), ModelVaddsws);

    // vcmpgtsh: signed and strictly greater. 1>0, 0>1, 32767>-32768,
    // -32768>32767, -1>0, 0>-1, 5>5, 5>4.
    {
        const Bytes a = Halves({0x0001, 0x0000, 0x7FFF, 0x8000, 0xFFFF, 0x0000, 0x0005, 0x0005});
        const Bytes b = Halves({0x0000, 0x0001, 0x8000, 0x7FFF, 0x0000, 0xFFFF, 0x0005, 0x0004});
        const Bytes mixed = Halves({0xFFFF, 0x0000, 0xFFFF, 0x0000, 0x0000, 0xFFFF, 0x0000, 0xFFFF});
        assert(Run(PpcVcmpgtsh, a, b) == mixed);
        // vcmpgtsh.: the same, and cr6 is "all" (lt), "none" (eq) or neither.
        PPCVRegister d, x = ToRegister(a), y = ToRegister(b);
        PPCCRRegister cr6 = Stale();
        PpcVcmpgtshRc(d, x, y, cr6);
        assert(FromRegister(d) == mixed && cr6.lt == 0 && cr6.gt == 0 && cr6.eq == 0 && cr6.so == 0);
        x = ToRegister(Halves({1, 1, 1, 1, 1, 1, 1, 1})); y = ToRegister(Bytes{});
        cr6 = Stale();
        PpcVcmpgtshRc(d, x, y, cr6);                                // every one greater
        assert(FromRegister(d) == Words(0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF) && cr6.lt == 1 && cr6.gt == 0 && cr6.eq == 0 && cr6.so == 0);
        cr6 = Stale();
        PpcVcmpgtshRc(d, y, x, cr6);                                // none
        assert(FromRegister(d) == Bytes{} && cr6.lt == 0 && cr6.gt == 0 && cr6.eq == 1 && cr6.so == 0);
        // One halfword of eight greater is neither, wherever it stands.
        for (int i = 0; i < 8; i++)
        {
            Bytes one{};
            SetHalf(one, i, 1);
            x = ToRegister(one);
            cr6 = Stale();
            PpcVcmpgtshRc(d, x, y, cr6);
            assert(cr6.lt == 0 && cr6.eq == 0 && Half(FromRegister(d), i) == 0xFFFF);
        }
    }
    Sweep(FORMS(PpcVcmpgtsh), ModelVcmpgtsh);
    SweepRecording(PpcVcmpgtshRc, PpcVcmpgtshRc_aab, PpcVcmpgtshRc_aba, PpcVcmpgtshRc_abb, PpcVcmpgtshRc_aaa, ModelVcmpgtsh);

    // vcmpgtsw.: words. 1>0, the least > the greatest, the greatest > the least, 0>0.
    {
        PPCVRegister d, x = ToRegister(Words(1, 0x80000000, 0x7FFFFFFF, 0)), y = ToRegister(Words(0, 0x7FFFFFFF, 0x80000000, 0));
        PPCCRRegister cr6 = Stale();
        PpcVcmpgtswRc(d, x, y, cr6);
        assert(FromRegister(d) == Words(0xFFFFFFFF, 0, 0xFFFFFFFF, 0) && cr6.lt == 0 && cr6.gt == 0 && cr6.eq == 0 && cr6.so == 0);
        x = ToRegister(Words(5, 0, 0x7FFFFFFF, 0xFFFFFFFF)); y = ToRegister(Words(4, 0xFFFFFFFF, 0, 0x80000000));
        cr6 = Stale();
        PpcVcmpgtswRc(d, x, y, cr6);                                // 5>4, 0>-1, max>0, -1>min: all
        assert(FromRegister(d) == Words(0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF) && cr6.lt == 1 && cr6.eq == 0);
        cr6 = Stale();
        PpcVcmpgtswRc(d, y, x, cr6);                                // and none the other way
        assert(FromRegister(d) == Bytes{} && cr6.lt == 0 && cr6.eq == 1);
    }
    SweepRecording(PpcVcmpgtswRc, PpcVcmpgtswRc_aab, PpcVcmpgtswRc_aba, PpcVcmpgtswRc_abb, PpcVcmpgtswRc_aaa, ModelVcmpgtsw);

    // The hook after vcmpgtuh.: cr6 from the comparison's result, whatever it held.
    {
        PPCVRegister result = ToRegister(Words(0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF, 0xFFFFFFFF));
        PPCCRRegister cr6 = Stale();
        PpcRecordCr6(result, cr6);
        assert(cr6.lt == 1 && cr6.gt == 0 && cr6.eq == 0 && cr6.so == 0);
        result = ToRegister(Bytes{});
        cr6 = Stale();
        PpcRecordCr6(result, cr6);
        assert(cr6.lt == 0 && cr6.gt == 0 && cr6.eq == 1 && cr6.so == 0);
        for (int i = 0; i < 8; i++)
        {
            Bytes one{};
            SetHalf(one, i, 0xFFFF);
            result = ToRegister(one);
            cr6 = Stale();
            PpcRecordCr6(result, cr6);
            assert(cr6.lt == 0 && cr6.gt == 0 && cr6.eq == 0 && cr6.so == 0);
            assert(FromRegister(result) == one);                    // the result is only read
        }
    }

    // vpkswus: signed words to unsigned halfwords, vA's four first. 1, 65535,
    // 65536 (held at 65535), -1 (zero); the least (zero), the greatest
    // (65535), 0x8000 (itself: the halfword is unsigned), 0.
    assert((Run(PpcVpkswus, Words(0x00000001, 0x0000FFFF, 0x00010000, 0xFFFFFFFF), Words(0x80000000, 0x7FFFFFFF, 0x00008000, 0x00000000))
            == Halves({0x0001, 0xFFFF, 0xFFFF, 0x0000, 0x0000, 0xFFFF, 0x8000, 0x0000})));
    // vpkuhus: unsigned halfwords to bytes, vA's eight first, held at 255.
    assert((Run(PpcVpkuhus, Halves({0x0000, 0x00FF, 0x0100, 0xFFFF, 0x007F, 0x0080, 0x8000, 0x0001}),
                            Halves({0x0102, 0x00FE, 0x7FFF, 0x0010, 0x0000, 0xFF00, 0x00FF, 0x0003}))
            == Bytes{0x00, 0xFF, 0xFF, 0xFF, 0x7F, 0x80, 0xFF, 0x01, 0xFF, 0xFE, 0xFF, 0x10, 0x00, 0xFF, 0xFF, 0x03}));
    Sweep(FORMS(PpcVpkswus), ModelVpkswus);
    Sweep(FORMS(PpcVpkuhus), ModelVpkuhus);

    // vrlh: each halfword turned left by the low four bits of vB's (so 0x10
    // is no turn and 0xFFF4 is four). 0x8001 by 1, 0x1234 by 4, 0xFFFF by 7,
    // 1 by 15, 0x8000 by 16, 0xABCD by 8, 0x00F0 by 0xFFF4, 1 by 0.
    assert((Run(PpcVrlh, Halves({0x8001, 0x1234, 0xFFFF, 0x0001, 0x8000, 0xABCD, 0x00F0, 0x0001}),
                         Halves({0x0001, 0x0004, 0x0007, 0x000F, 0x0010, 0x0008, 0xFFF4, 0x0000}))
            == Halves({0x0003, 0x2341, 0xFFFF, 0x8000, 0x8000, 0xCDAB, 0x0F00, 0x0001})));
    // With one register for all three (the XDK's WMV decoder has it so): each
    // halfword turned by its own low four bits. 0x1234 by 4, 0x00FF by 15, 0x8001 by 1,
    // 0x0010 by 0.
    {
        PPCVRegister v = ToRegister(Halves({0x1234, 0x00FF, 0x8001, 0x0010, 0, 0, 0, 0}));
        PpcVrlh_aaa(v);
        assert((FromRegister(v) == Halves({0x2341, 0x807F, 0x0003, 0x0010, 0, 0, 0, 0})));
    }
    Sweep(FORMS(PpcVrlh), ModelVrlh);

    // vsrb, vsrab: each byte moved right by the low three bits of vB's (9 is
    // one, 0xF8 and 8 are none); zeros come in, or the sign.
    {
        const Bytes a{0x80, 0xFF, 0x01, 0x7F, 0xF0, 0x0F, 0xAA, 0x55, 0x80, 0x80, 0, 0, 0, 0, 0, 0xFF};
        const Bytes b{0x01, 0x07, 0x01, 0x03, 0x04, 0x02, 0x09, 0xF8, 0x07, 0x08, 0, 0, 0, 0, 0, 0x04};
        assert((Run(PpcVsrb, a, b) == Bytes{0x40, 0x01, 0x00, 0x0F, 0x0F, 0x03, 0x55, 0x55, 0x01, 0x80, 0, 0, 0, 0, 0, 0x0F}));
        assert((Run(PpcVsrab, a, b) == Bytes{0xC0, 0xFF, 0x00, 0x0F, 0xFF, 0x03, 0xD5, 0x55, 0xFF, 0x80, 0, 0, 0, 0, 0, 0xFF}));
    }
    Sweep(FORMS(PpcVsrb), ModelVsrb);
    Sweep(FORMS(PpcVsrab), ModelVsrab);

    // vctuxs with no scale: towards zero; below zero, minus zero and a NaN
    // are 0; 2^32 and above, and plus infinity, 0xFFFFFFFF.
    {
        const float nan = std::numeric_limits<float>::quiet_NaN(), infinity = std::numeric_limits<float>::infinity();
        assert(Run(PpcVctuxs, Floats(1.5f, -1.0f, 4294967296.0f, 3.99f)) == Words(1, 0, 0xFFFFFFFF, 3));
        assert(Run(PpcVctuxs, Floats(nan, infinity, -infinity, 0.0f)) == Words(0, 0xFFFFFFFF, 0, 0));
        // The largest float below 2^32, 2^31 (past a signed word), 2^24, and just under one.
        assert(Run(PpcVctuxs, Floats(4294967040.0f, 2147483648.0f, 16777216.0f, 0.999f)) == Words(0xFFFFFF00, 0x80000000, 0x01000000, 0));
        // Minus zero, the smallest denormal, a signalling NaN's bits, 1e10.
        assert(Run(PpcVctuxs, Words(0x80000000, 0x00000001, 0x7F800001, 0x501502F9)) == Words(0, 0, 0, 0xFFFFFFFF));
        // In place.
        assert(Run(PpcVctuxs_aa, Floats(255.9f, 256.0f, -0.5f, 65535.5f)) == Words(255, 256, 0, 65535));
    }
    for (int n = 0; n < 20000; n++)
    {
        // Random bits are mostly huge or tiny: half the sweep is numbers a
        // decoder converts, some of them negative.
        Bytes b = Random();
        if (n & 1) b = Floats(float(int32_t(rng() >> 40)) / 16.0f, float(rng() >> 32) * 1.5f, float(int32_t(rng() >> 50)), float(rng() >> 31));
        assert(Run(PpcVctuxs, b) == ModelVctuxs(b));
        assert(Run(PpcVctuxs_aa, b) == ModelVctuxs(b));
    }

    // vrfip: up to a whole number. 1.5 -> 2, -1.5 -> -1, 2 -> 2, -0.25 -> -0.
    {
        const float infinity = std::numeric_limits<float>::infinity();
        assert(Run(PpcVrfip, Floats(1.5f, -1.5f, 2.0f, -0.25f)) == Words(0x40000000, 0xBF800000, 0x40000000, 0x80000000));
        // 0.0001 -> 1, -0 stays -0, 2^24 (no fraction left) stays, -2.5 -> -2.
        assert(Run(PpcVrfip, Floats(0.0001f, -0.0f, 16777216.0f, -2.5f)) == Words(0x3F800000, 0x80000000, 0x4B800000, 0xC0000000));
        // The infinities stay, a quiet NaN stays as it is.
        assert(Run(PpcVrfip, Words(BitsOf(infinity), BitsOf(-infinity), 0x7FC00000, 0xFFC12345)) == Words(0x7F800000, 0xFF800000, 0x7FC00000, 0xFFC12345));
        // A denormal is zero to the console's vector unit: plus and minus the
        // smallest, the largest; and the smallest normal number goes up to 1.
        assert(Run(PpcVrfip, Words(0x00000001, 0x80000001, 0x007FFFFF, 0x00800000)) == Words(0x00000000, 0x80000000, 0x00000000, 0x3F800000));
        assert(Run(PpcVrfip_aa, Floats(7.25f, -7.25f, 0.5f, -0.5f)) == Floats(8.0f, -7.0f, 1.0f, -0.0f));
    }
    for (int n = 0; n < 20000; n++)
    {
        Bytes b = Random();
        if (n & 1) b = Floats(float(int32_t(rng() >> 40)) / 64.0f, float(int32_t(rng() >> 44)) / 1024.0f, float(int32_t(rng() >> 56)) / 3.0f, float(int32_t(rng() >> 33)));
        // A signalling NaN is made quiet by the instruction and by the model alike.
        assert(Run(PpcVrfip, b) == ModelVrfip(b));
        assert(Run(PpcVrfip_aa, b) == ModelVrfip(b));
    }

    // vupkd3d128. Half floats: 0x3C00 is 1, 0xC000 is -2, 0x3800 is 0.5,
    // 0x4000 is 2, 0xBC00 is -1, 0x0001 the smallest denormal (2^-24),
    // 0x7BFF the largest number below the exponent of 31 (65504), 0x7C00 that
    // exponent's first (65536 here, an infinity elsewhere), 0x8000 minus zero.
    {
        // Two: halfwords 6 and 7 are x and y; the other six are not read.
        const Bytes two = Halves({0x1111, 0x2222, 0x3333, 0x4444, 0x5555, 0x6666, 0x3C00, 0xC000});
        assert(Run(PpcVupkd3dHalf2, two) == Floats(1.0f, -2.0f, 0.0f, 1.0f));
        assert(Run(PpcVupkd3dHalf2_aa, two) == Floats(1.0f, -2.0f, 0.0f, 1.0f));
        // Four: halfwords 4 to 7.
        const Bytes four = Halves({0x1111, 0x2222, 0x3333, 0x4444, 0x3800, 0x0001, 0x7BFF, 0x7C00});
        assert(Run(PpcVupkd3dHalf4, four) == Floats(0.5f, 5.9604644775390625e-8f, 65504.0f, 65536.0f));
        assert(Run(PpcVupkd3dHalf4_aa, Halves({0, 0, 0, 0, 0x3C00, 0x4000, 0xBC00, 0x3800})) == Floats(1.0f, 2.0f, -1.0f, 0.5f));
        const Bytes zeros = Halves({0, 0, 0, 0, 0x8000, 0x0000, 0x03FF, 0x0400});
        assert(Run(PpcVupkd3dHalf4, zeros) == Words(0x80000000, 0x00000000, 0x387FC000, 0x38800000));
        // Four shorts, halfwords 4 to 7, each added to the bits of 3.0
        // (0x40400000): 0, 1, -1, the greatest, and the least.
        const Bytes shorts = Halves({0x1111, 0x2222, 0x3333, 0x4444, 0x0000, 0x0001, 0xFFFF, 0x7FFF});
        assert(Run(PpcVupkd3dShort4, shorts) == Words(0x40400000, 0x40400001, 0x403FFFFF, 0x40407FFF));
        assert(Run(PpcVupkd3dShort4_aa, Halves({0, 0, 0, 0, 0x8000, 0x8001, 0x0100, 0xFF00})) == Words(0x403F8000, 0x403F8001, 0x40400100, 0x403FFF00));
        // What the caller's multiply-add makes of them: (x - 3) * 2^22 / 32767
        // is the short over 32767, so 0x7FFF is 1 and 0x8001 is -1.
        const Bytes ends = Run(PpcVupkd3dShort4, Halves({0, 0, 0, 0, 0x7FFF, 0x8001, 0x0000, 0x4000}));
        const float scale = 4194304.0f / 32767.0f;
        assert((FloatOf(Word(ends, 0)) - 3.0f) * scale == 1.0f && (FloatOf(Word(ends, 1)) - 3.0f) * scale == -1.0f);
        assert((FloatOf(Word(ends, 2)) - 3.0f) * scale == 0.0f && (FloatOf(Word(ends, 3)) - 3.0f) * scale == 16384.0f / 32767.0f);
    }
    // Every half and every short there is, in each of the places one is read from.
    for (uint32_t h = 0; h < 0x10000; h++)
    {
        const uint16_t other = uint16_t(h * 40503u + 1);
        const Bytes four = Halves({0xDEAD, 0xBEEF, 0xDEAD, 0xBEEF, uint16_t(h), other, uint16_t(~h), uint16_t(other ^ 0x8000)});
        assert(Run(PpcVupkd3dHalf4, four) == ModelHalf4(four) && Run(PpcVupkd3dHalf4_aa, four) == ModelHalf4(four));
        assert(Run(PpcVupkd3dHalf2, four) == ModelHalf2(four) && Run(PpcVupkd3dHalf2_aa, four) == ModelHalf2(four));
        assert(Run(PpcVupkd3dShort4, four) == ModelShort4(four) && Run(PpcVupkd3dShort4_aa, four) == ModelShort4(four));
    }

    // mulhd: the upper half of the signed product.
    {
        auto mulhd = [](int64_t a, int64_t b) { PPCRegister d, ra, rb; d.u64 = 0; ra.s64 = a; rb.s64 = b; PpcMulhd(d, ra, rb); return d.s64; };
        assert(mulhd(0, 0) == 0);
        assert(mulhd(1, -1) == -1);                                          // -1 over 128 bits
        assert(mulhd(-1, -1) == 0);
        assert(mulhd(INT64_MAX, 2) == 0);                                    // 2^64 - 2: nothing in the upper half
        assert(mulhd(0x4000000000000000ll, 4) == 1);                         // 2^64
        assert(mulhd(INT64_MAX, INT64_MAX) == 0x3FFFFFFFFFFFFFFFll);         // (2^63-1)^2 >> 64
        assert(mulhd(INT64_MIN, INT64_MIN) == 0x4000000000000000ll);         // 2^126 >> 64
        assert(mulhd(INT64_MIN, 1) == -1);
        assert(mulhd(0x100000000ll, 0x100000000ll) == 1);                    // 2^64 >> 64
        assert(mulhd(-0x100000000ll, 0x100000000ll) == -1);                  // -2^64 >> 64
        // A division by a constant done as a multiplication by its
        // reciprocal, which is what the compiler writes it for: 2^64/10
        // rounded up, times n, is n/10 in the upper half.
        assert(mulhd(0x199999999999999All, 1234567890123ll) == 123456789012ll);
        // The forms: d = a, d = b, a = b, all three.
        PPCRegister x, y;
        x.s64 = -5; y.s64 = 0x4000000000000000ll;
        PpcMulhd_aab(x, y);
        assert(x.s64 == -2 && y.s64 == 0x4000000000000000ll);                // -5 * 2^62 >> 64 = floor(-1.25)
        x.s64 = -5; y.s64 = 0x4000000000000000ll;
        PpcMulhd_aba(y, x);
        assert(y.s64 == -2 && x.s64 == -5);
        x.s64 = 0; y.s64 = 0x100000000ll;
        PpcMulhd_abb(x, y);
        assert(x.s64 == 1 && y.s64 == 0x100000000ll);
        x.s64 = INT64_MIN;
        PpcMulhd_aaa(x);
        assert(x.s64 == 0x4000000000000000ll);
        std::mt19937_64 numbers(3424);
        for (int n = 0; n < 20000; n++)
        {
            // Against the product put together from 32-bit halves.
            const int64_t a = int64_t(numbers()), b = int64_t(numbers() >> (numbers() & 63));
            const uint64_t ua = uint64_t(a), ub = uint64_t(b);
            const uint64_t ll = (ua & 0xFFFFFFFF) * (ub & 0xFFFFFFFF), lh = (ua & 0xFFFFFFFF) * (ub >> 32);
            const uint64_t hl = (ua >> 32) * (ub & 0xFFFFFFFF), hh = (ua >> 32) * (ub >> 32);
            const uint64_t middle = (ll >> 32) + (lh & 0xFFFFFFFF) + (hl & 0xFFFFFFFF);
            uint64_t upper = hh + (lh >> 32) + (hl >> 32) + (middle >> 32);  // of the unsigned product
            if (a < 0) upper -= ub;                                          // and the signs' share
            if (b < 0) upper -= ua;
            assert(mulhd(a, b) == int64_t(upper));
        }
    }

    // mfctr: the count register, whole.
    {
        PPCRegister d, ctr;
        d.u64 = 0; ctr.u64 = 0x123456789ABCDEF0ull;
        PpcMfctr(d, ctr);
        assert(d.u64 == 0x123456789ABCDEF0ull && ctr.u64 == 0x123456789ABCDEF0ull);
    }

    // bdnzt: the count goes down whatever happens; taken while its low word is
    // not zero and the field's bit is set (eq here: the comparison was equal).
    {
        auto step = [](uint64_t count, bool equal, uint64_t& after)
        {
            PPCRegister ctr; ctr.u64 = count;
            PPCCRRegister cr{}; cr.eq = equal; cr.lt = !equal; cr.gt = 1; cr.so = 1; // only eq is read
            const bool taken = PpcBdnzt_eq(ctr, cr);
            after = ctr.u64;
            return taken;
        };
        uint64_t after;
        assert(step(5, true, after) && after == 4);
        assert(!step(5, false, after) && after == 4);
        assert(!step(1, true, after) && after == 0);
        assert(!step(1, false, after) && after == 0);
        assert(step(0, true, after) && after == 0xFFFFFFFFFFFFFFFFull);      // a count of zero goes round
        assert(!step(0x100000001ull, true, after) && after == 0x100000000ull); // the count is the low word
        // A loop of the kind: compare up to n pairs, leave at the first that
        // differ or when the count runs out.
        const int left[] = {7, 8, 9, 10}, right[] = {7, 8, 0, 10};
        PPCRegister ctr; ctr.u64 = 4;
        PPCCRRegister cr{};
        int compared = 0;
        do { cr.eq = left[compared] == right[compared]; compared++; } while (PpcBdnzt_eq(ctr, cr));
        assert(compared == 3 && !cr.eq && ctr.u64 == 1);
        // The other three bits, each read alone: every setting of the field,
        // with a count that goes on (3 -> 2) and one that ends (1 -> 0).
        for (int bits = 0; bits < 16; bits++)
        {
            struct { bool (*hook)(PPCRegister&, PPCCRRegister&); int bit; } const each[] =
                { { PpcBdnzt_lt, 1 }, { PpcBdnzt_gt, 2 }, { PpcBdnzt_eq, 4 }, { PpcBdnzt_so, 8 } };
            for (const auto& one : each)
            {
                PPCCRRegister field{};
                field.lt = bits & 1; field.gt = (bits >> 1) & 1; field.eq = (bits >> 2) & 1; field.so = (bits >> 3) & 1;
                PPCRegister count; count.u64 = 3;
                assert(one.hook(count, field) == ((bits & one.bit) != 0) && count.u64 == 2);
                count.u64 = 1;
                assert(!one.hook(count, field) && count.u64 == 0);
            }
        }
    }

    // bso, bns, bsolr: the hook says whether the field's summary bit is set,
    // and reads nothing else of it.
    for (int bits = 0; bits < 16; bits++)
    {
        PPCCRRegister cr{};
        cr.lt = bits & 1; cr.gt = (bits >> 1) & 1; cr.eq = (bits >> 2) & 1; cr.so = (bits >> 3) & 1;
        assert(PpcCrSummary(cr) == ((bits & 8) != 0));
        assert(cr.lt == (bits & 1) && cr.gt == ((bits >> 1) & 1) && cr.eq == ((bits >> 2) & 1) && cr.so == ((bits >> 3) & 1));
    }
    // After a floating comparison the bit is "unordered": one of the two was not a number.
    {
        PPCCRRegister cr{};
        cr.compare(1.0, std::numeric_limits<double>::quiet_NaN());
        assert(PpcCrSummary(cr));
        cr.compare(1.0, 2.0);
        assert(!PpcCrSummary(cr));
    }

    // cror and crorc: the result's bit from two others, each in a field of
    // its own; the result field's other bits and the two operands stay.
    for (int bits = 0; bits < 4096; bits++)
    {
        auto field = [](int four) { PPCCRRegister cr{}; cr.lt = four & 1; cr.gt = (four >> 1) & 1; cr.eq = (four >> 2) & 1; cr.so = (four >> 3) & 1; return cr; };
        auto same = [](const PPCCRRegister& x, const PPCCRRegister& y) { return x.lt == y.lt && x.gt == y.gt && x.eq == y.eq && x.so == y.so; };
        const PPCCRRegister d0 = field(bits & 15), a0 = field((bits >> 4) & 15), b0 = field((bits >> 8) & 15);
        // cror eq(d), lt(a), eq(b): d.eq = a.lt | b.eq.
        PPCCRRegister d = d0, a = a0, b = b0;
        PpcCror_eq_lt_eq(d, a, b);
        assert(d.eq == ((a0.lt || b0.eq) ? 1 : 0) && d.lt == d0.lt && d.gt == d0.gt && d.so == d0.so && same(a, a0) && same(b, b0));
        // cror eq(d), gt(a), eq(b): d.eq = a.gt | b.eq.
        d = d0;
        PpcCror_eq_gt_eq(d, a, b);
        assert(d.eq == ((a0.gt || b0.eq) ? 1 : 0) && d.lt == d0.lt && d.gt == d0.gt && d.so == d0.so && same(a, a0) && same(b, b0));
        // crorc eq(d), eq(a), lt(b): d.eq = a.eq | not b.lt.
        d = d0;
        PpcCrorc_eq_eq_lt(d, a, b);
        assert(d.eq == ((a0.eq || !b0.lt) ? 1 : 0) && d.lt == d0.lt && d.gt == d0.gt && d.so == d0.so && same(a, a0) && same(b, b0));
    }
    // By hand: cror of 0|0, 1|0, 0|1; crorc of 0|~1 (the only zero), 0|~0, 1|~1.
    {
        PPCCRRegister d{}, a{}, b{};
        d.eq = 1;
        PpcCror_eq_lt_eq(d, a, b);
        assert(d.eq == 0);
        a.lt = 1;
        PpcCror_eq_lt_eq(d, a, b);
        assert(d.eq == 1);
        a.lt = 0; b.eq = 1; d.eq = 0;
        PpcCror_eq_lt_eq(d, a, b);
        assert(d.eq == 1);
        PPCCRRegister e{}, f{}, g{};
        e.eq = 1; g.lt = 1;
        PpcCrorc_eq_eq_lt(e, f, g);
        assert(e.eq == 0);
        g.lt = 0;
        PpcCrorc_eq_eq_lt(e, f, g);
        assert(e.eq == 1);
        e.eq = 0; f.eq = 1; g.lt = 1;
        PpcCrorc_eq_eq_lt(e, f, g);
        assert(e.eq == 1);
    }

    std::puts("ppc_extra_instructions_general_test: twenty-four instructions, three unpacks and vcmpgtuh.'s cr6 as defined");
    return 0;
}
