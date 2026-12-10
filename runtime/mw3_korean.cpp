// Korean localization runtime hooks for Modern Warfare 3 campaign.
//
// Reads <game>/mw3_korean.bin (extracted from the .korean section at
// 0x8433F000..0x84410B70) into guest memory, relocates its string and glyph
// pointers, and intercepts localized string lookups, CP949 2-byte character
// decoding, raw text draw/width calls, movie subtitle table lookups, and font
// asset registration. When mw3_korean.bin is absent, every hook is a pass-through.
#include <ppc_recomp_shared.h>
#include "mw3_korean.h"
#include "title.h"
#include "guest.h"
#include "log.h"
#include "install/install.h"
#include "kernel/kernel.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(MW3_TITLE) && !defined(MW3_TITLE_MP) && defined(T_MW3_KOREAN)

namespace
{
    constexpr uint32_t kOrigBase = 0x8433F000u;
    constexpr uint32_t kGlyphStride = 24u;

    std::once_flag g_initOnce;
    bool g_loaded = false;
    uint32_t g_guestBase = 0;
    uint32_t g_glyphCount = 0;
    uint32_t g_glyphTables[6]{};
    std::unordered_map<std::string, uint32_t> g_locMap;
    std::unordered_map<std::string, uint32_t> g_rawMap;
    std::unordered_set<uint16_t> g_extraCp949;

    uint32_t ReadBe32(const std::vector<uint8_t>& buf, size_t off)
    {
        return (uint32_t(buf[off]) << 24) | (uint32_t(buf[off + 1]) << 16) |
               (uint32_t(buf[off + 2]) << 8) | uint32_t(buf[off + 3]);
    }

    uint16_t ReadBe16(const std::vector<uint8_t>& buf, size_t off)
    {
        return uint16_t((uint16_t(buf[off]) << 8) | uint16_t(buf[off + 1]));
    }

    bool ValidOrigVa(uint32_t va, size_t totalSize)
    {
        return va >= kOrigBase && (va - kOrigBase) < totalSize;
    }

    uint32_t Reloc(uint32_t origVa)
    {
        return g_guestBase + (origVa - kOrigBase);
    }

    void EnsureLoaded(uint8_t* base)
    {
        std::call_once(g_initOnce, [base]() {
            const std::filesystem::path path = install::GameFolder() / "mw3_korean.bin";
            std::ifstream in(path, std::ios::binary);
            if (!in)
            {
                LOGI("mw3_korean: %s not found; Korean hooks inactive", path.string().c_str());
                return;
            }
            std::vector<uint8_t> raw((std::istreambuf_iterator<char>(in)), {});
            if (raw.size() < 48)
            {
                LOGW("mw3_korean: %s too small (%zu bytes)", path.string().c_str(), raw.size());
                return;
            }

            const uint32_t locCount = ReadBe32(raw, 0x00);
            const uint32_t locTable = ReadBe32(raw, 0x04);
            const uint32_t rawCount = ReadBe32(raw, 0x08);
            const uint32_t rawTable = ReadBe32(raw, 0x0C);
            const uint32_t glyphCount = ReadBe32(raw, 0x10);
            uint32_t origGlyphs[6]{};
            for (int i = 0; i < 6; i++)
                origGlyphs[i] = ReadBe32(raw, 0x14 + size_t(i) * 4);

            if (!ValidOrigVa(locTable, raw.size()) || !ValidOrigVa(rawTable, raw.size()))
            {
                LOGW("mw3_korean: invalid table pointers in header");
                return;
            }
            for (int i = 0; i < 6; i++)
            {
                if (!ValidOrigVa(origGlyphs[i], raw.size()))
                {
                    LOGW("mw3_korean: invalid glyph table %d pointer 0x%08X", i, origGlyphs[i]);
                    return;
                }
            }

            const uint32_t guestMem = kernel::AllocateGuest(uint32_t(raw.size()), 0x1000);
            if (!guestMem)
            {
                LOGE("mw3_korean: failed to allocate %zu bytes in guest memory", raw.size());
                return;
            }
            std::memcpy(base + guestMem, raw.data(), raw.size());
            g_guestBase = guestMem;
            g_glyphCount = glyphCount;
            for (int i = 0; i < 6; i++)
                g_glyphTables[i] = Reloc(origGlyphs[i]);

            g_locMap.reserve(locCount);
            const size_t locOff = locTable - kOrigBase;
            for (uint32_t i = 0; i < locCount && locOff + size_t(i + 1) * 8 <= raw.size(); i++)
            {
                const uint32_t kVa = ReadBe32(raw, locOff + size_t(i) * 8);
                const uint32_t vVa = ReadBe32(raw, locOff + size_t(i) * 8 + 4);
                if (ValidOrigVa(kVa, raw.size()) && ValidOrigVa(vVa, raw.size()))
                {
                    const char* kStr = reinterpret_cast<const char*>(base + Reloc(kVa));
                    g_locMap.emplace(kStr, Reloc(vVa));
                }
            }

            g_rawMap.reserve(rawCount);
            const size_t rawOff = rawTable - kOrigBase;
            for (uint32_t i = 0; i < rawCount && rawOff + size_t(i + 1) * 8 <= raw.size(); i++)
            {
                const uint32_t sVa = ReadBe32(raw, rawOff + size_t(i) * 8);
                const uint32_t dVa = ReadBe32(raw, rawOff + size_t(i) * 8 + 4);
                if (ValidOrigVa(sVa, raw.size()) && ValidOrigVa(dVa, raw.size()))
                {
                    const char* sStr = reinterpret_cast<const char*>(base + Reloc(sVa));
                    g_rawMap.emplace(sStr, Reloc(dVa));
                }
            }

            const size_t g3Off = origGlyphs[3] - kOrigBase;
            for (uint32_t i = 96; i < glyphCount && g3Off + size_t(i + 1) * kGlyphStride <= raw.size(); i++)
            {
                const uint16_t letter = ReadBe16(raw, g3Off + size_t(i) * kGlyphStride);
                if (letter >= 0x8000u)
                    g_extraCp949.insert(letter);
            }

            g_loaded = true;
            LOGI("mw3_korean: loaded %zu loc, %zu raw, %u glyphs (%zu extra CP949) at guest 0x%08X",
                 g_locMap.size(), g_rawMap.size(), g_glyphCount, g_extraCp949.size(), g_guestBase);
        });
    }

    uint32_t LookupRaw(uint8_t* base, uint32_t guestStr)
    {
        if (!g_loaded || !guestStr) return 0;
        const char* text = reinterpret_cast<const char*>(base + guestStr);
        if (!text[0]) return 0;
        const auto it = g_rawMap.find(text);
        return it != g_rawMap.end() ? it->second : 0;
    }
}

void mw3korean::OnFontAsset(uint8_t* base, uint32_t font)
{
    EnsureLoaded(base);
    if (!g_loaded || !font) return;
    const uint32_t glyphCount = PPC_LOAD_U32(font + 8);
    if (glyphCount < 200u) return;
    const uint32_t height = PPC_LOAD_U32(font + 4);
    int idx = 3;
    switch (height)
    {
    case 16u: idx = 0; break;
    case 24u: idx = 1; break;
    case 27u: idx = 2; break;
    case 35u: idx = 4; break;
    case 42u: idx = 5; break;
    default:  idx = 3; break;
    }
    PPC_STORE_U32(font + 20, g_glyphTables[idx]);
    PPC_STORE_U32(font + 8, g_glyphCount);
}

GUEST_HOOK(T_SEH_StringEd_GetString_A)
{
    EnsureLoaded(base);
    if (g_loaded && ctx.r3.u32)
    {
        const char* key = reinterpret_cast<const char*>(base + ctx.r3.u32);
        const auto it = g_locMap.find(key);
        if (it != g_locMap.end())
        {
            ctx.r3.u64 = it->second;
            return;
        }
    }
    GUEST_ORIG(T_SEH_StringEd_GetString_A)(ctx, base);
}

GUEST_HOOK(T_SEH_StringEd_GetString_B)
{
    EnsureLoaded(base);
    if (g_loaded && ctx.r3.u32)
    {
        const char* key = reinterpret_cast<const char*>(base + ctx.r3.u32);
        const auto it = g_locMap.find(key);
        if (it != g_locMap.end())
        {
            ctx.r3.u64 = it->second;
            return;
        }
    }
    GUEST_ORIG(T_SEH_StringEd_GetString_B)(ctx, base);
}

GUEST_HOOK(T_SEH_DecodeLetter)
{
    EnsureLoaded(base);
    if (g_loaded)
    {
        const uint8_t b0 = ctx.r3.u8;
        const uint8_t b1 = ctx.r4.u8;
        const uint16_t code = uint16_t((uint16_t(b0) << 8) | uint16_t(b1));
        const bool isHangul = (b0 >= 0xB0u && b0 <= 0xC8u && b1 > 0xA0u && b1 != 0xFFu);
        const bool isExtra = (!isHangul && b0 >= 0x80u && g_extraCp949.count(code) != 0);
        if (isHangul || isExtra)
        {
            if (ctx.r5.u32) PPC_STORE_U32(ctx.r5.u32, 2u);
            if (ctx.r6.u32) PPC_STORE_U32(ctx.r6.u32, 0u);
            ctx.r3.u64 = code;
            return;
        }
    }
    GUEST_ORIG(T_SEH_DecodeLetter)(ctx, base);
}

GUEST_HOOK(T_R_AddCmdDrawText)
{
    EnsureLoaded(base);
    if (const uint32_t repl = LookupRaw(base, ctx.r3.u32))
        ctx.r3.u64 = repl;
    GUEST_ORIG(T_R_AddCmdDrawText)(ctx, base);
}

GUEST_HOOK(T_R_TextWidth)
{
    EnsureLoaded(base);
    if (const uint32_t repl = LookupRaw(base, ctx.r3.u32))
        ctx.r3.u64 = repl;
    GUEST_ORIG(T_R_TextWidth)(ctx, base);
}

GUEST_HOOK(T_StringTable_GetColumnValueForRow)
{
    EnsureLoaded(base);
    GUEST_ORIG(T_StringTable_GetColumnValueForRow)(ctx, base);
    if (const uint32_t repl = LookupRaw(base, ctx.r3.u32))
        ctx.r3.u64 = repl;
}

#else

void mw3korean::OnFontAsset(uint8_t*, uint32_t) {}

#endif
