#include "settings.h"

#include <cstdlib>
#include <fstream>

std::string settings::Load(const std::filesystem::path& path)
{
    std::string set;
    std::ifstream file(path);
    for (std::string line; std::getline(file, line);)
    {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        const size_t equals = line.find('=');
        // The runtime's own switches, not a way to set any variable at all.
        if (equals == std::string::npos || line.rfind("MW2_", 0) != 0) continue;
        const std::string name = line.substr(0, equals), value = line.substr(equals + 1);
        if (std::getenv(name.c_str())) continue;
#ifdef _WIN32
        _putenv_s(name.c_str(), value.c_str());
#else
        setenv(name.c_str(), value.c_str(), 0);
#endif
        // A password stays out of the log, which a bug report publishes.
        const bool secret = name.find("PASSWORD") != std::string::npos;
        set += (set.empty() ? "" : " ") + (secret ? name + "=(hidden)" : line);
    }
    return set;
}

namespace
{
    bool WellFormed(const std::string& name)
    {
        for (char c : name)
            if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) return false;
        return !name.empty();
    }

    bool StartsWith(const std::string& name, const char* prefix) { return name.rfind(prefix, 0) == 0; }

    // The lines of `path` whose name `wanted` accepts, set as Load sets a
    // switch, and what was set as "NAME=value NAME=value" in file order.
    std::string LoadWhere(const std::filesystem::path& path, bool (*wanted)(const std::string&))
    {
        std::string set;
        std::ifstream file(path);
        for (std::string line; std::getline(file, line);)
        {
            const auto blank = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
            while (!line.empty() && blank(line.back())) line.pop_back();
            size_t first = 0;
            while (first < line.size() && blank(line[first])) ++first;
            line.erase(0, first);
            const size_t equals = line.find('=');
            if (line.empty() || line[0] == '#' || equals == std::string::npos) continue;
            const std::string name = line.substr(0, equals);
            if (!WellFormed(name) || !wanted(name)) continue;
            std::string value = line.substr(equals + 1);
            if (value.size() >= 2 && (value.front() == '"' || value.front() == '\'') && value.back() == value.front())
                value = value.substr(1, value.size() - 2);
            if (value.empty() || std::getenv(name.c_str())) continue;
#ifdef _WIN32
            _putenv_s(name.c_str(), value.c_str());
#else
            setenv(name.c_str(), value.c_str(), 0);
#endif
            set += (set.empty() ? "" : " ") + name + "=" + value;
        }
        return set;
    }

    std::string g_switches;
}

bool settings::IsDriverVariable(const std::string& name)
{
    for (const char* prefix : kDriverVariablePrefixes)
        if (StartsWith(name, prefix)) return WellFormed(name);
    return false;
}

bool settings::IsDiagnosticSwitch(const std::string& name)
{
    if (!WellFormed(name)) return false;
    // Traces, dumps, timings and counters, and the renderer's experiments
    // that docs/switches.md names for a player to try; none of them is a
    // setting the app has (those, and anything that would change what the
    // player chose, are not here).
    for (const char* prefix : { "MW2_TRACE_", "MW2_PIXEL_", "MW2_DEBUG_", "MW2_DUMP_", "MW2_TIME_", "MW2_COUNT_" })
        if (StartsWith(name, prefix)) return true;
    for (const char* exact : { "MW2_DUMP", "MW2_STUTTERS", "MW2_REPORT", "MW2_REPORT_SECONDS", "MW2_ENGINE_LOG",
                               "MW2_LOG_TIME", "MW2_LOG_ALL", "MW2_WATCHDOG", "MW2_FRAME_LOG", "MW2_FRAME_LOG_SHADERS",
                               "MW2_SHADER_STATS", "MW2_SHADER_IR", "MW2_VERTEX_TEXELS", "MW2_KEEP_VERTICES",
                               "MW2_HOST_ORDER", "MW2_FINITE_POSITION", "MW2_ADRENO_BC", "MW2_FORCE_BC_HW",
                               "MW2_FORCE_BC_DECOMPRESS", "MW2_ADRENO6_UBWC", "MW2_NO_PIPELINE_LIBRARIES",
                               "MW2_FORCE_PIPELINE_LIBRARIES", "MW2_FORCE_LEGACY_RENDERING", "MW2_NO_SHADOW",
                               "MW2_NO_CULL", "MW2_NO_DEPTH_TEST", "MW2_NO_STENCIL_TEST", "MW2_NO_MERGE",
                               "MW2_JOIN_SEGMENTS", "MW2_TIGHT_PASSES", "MW2_DEPTH_ONLY_STAYS", "MW2_UNTESTED_PROGRAMS",
                               "MW2_NO_PARAM_GEN", "MW2_MALI_FRAME_PASS",
                               "MW2_FRAME_DRAWN", "MW2_FRAGMENT_READS", "MW2_STATE_AFTER_BIND", "MW2_STATE_AT_DRAWS", "MW2_RELAXED_PIXELS",
                               "MW2_TEXTURE_PARTS", "MW2_TEXTURES_AT_BIND", "MW2_TEXTURES_AHEAD", "MW2_ONE_PIPELINE_CREATION",
                               "MW2_PARALLEL_PIPELINES",
                               "MW2_POLL_YIELD", "MW2_SHARE_PROCESSOR", "MW2_RECORD_THREAD", "MW2_ONLY_SHADER",
                               "MW2_SKIP_SHADER" })
        if (name == exact) return true;
    // What the screen-off pause came with (runtime/away.cpp): how long a game
    // with other players in it is kept, dark, after the screen is lost, before
    // it leaves their match. A player is asked to shorten it for a test of the
    // end (docs/switches.md); the app has no setting of it for the file to
    // override.
    if (name == "MW2_AWAY_KEEP") return true;
    // What came in from the K56 contest's entry c3 in December 2026, each a
    // switch a player may be asked to turn off or on (docs/switches.md): the
    // software decoder's rows of blocks, a title's busy waits that sleep
    // (MW2_POLL_YIELD is above), and the lists of known pipelines.
    for (const char* exact : { "MW2_BC_ROWS", "MW2_YIELD_SLEEP_US", "MW2_SLEEP0_YIELD", "MW2_JQ_WAIT_US", "MW2_JQ_LAPS",
                               "MW2_JQ_GAP_US", "MW2_JQ_TRACE", "MW2_KNOWN_PIPELINES", "MW2_WARMUP_SPRINT" })
        if (name == exact) return true;
    return false;
}

std::string settings::LoadDriverVariables(const std::filesystem::path& path)
{
    return LoadWhere(path, IsDriverVariable);
}

std::string settings::LoadDiagnosticSwitches(const std::filesystem::path& path)
{
    g_switches = LoadWhere(path, IsDiagnosticSwitch);
    return g_switches;
}

const std::string& settings::DiagnosticSwitchesLoaded() { return g_switches; }
