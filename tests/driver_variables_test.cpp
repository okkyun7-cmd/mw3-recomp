// The graphics driver's variables a game folder's .env gives Turnip
// (settings::LoadDriverVariables, runtime/settings.cpp): FD_, TU_, IR3_, MESA_
// and a community PanVK's PANVK_, PAN_ and BIFROST_ names only, quotes and blanks and comments dealt with, a variable the
// environment already has left alone, and none of the runtime's own MW2_
// switches or any other variable (LD_PRELOAD) taken from the file.
#include "settings.h"
#include "env.h"

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace
{
    int g_failures = 0;

    void Check(bool ok, const std::string& what)
    {
        if (ok) return;
        g_failures++;
        std::printf("FAILED: %s\n", what.c_str());
    }

    std::string Get(const char* name)
    {
        const char* value = std::getenv(name);
        return value ? value : "<unset>";
    }

    void Set(const char* name, const char* value)
    {
#ifdef _WIN32
        _putenv_s(name, value);
#else
        setenv(name, value, 1);
#endif
    }
}

int main()
{
    const auto file = std::filesystem::temp_directory_path() / "mw2_driver_variables_test.env";
    {
        std::ofstream out(file, std::ios::binary);
        out << "# a comment\r\n"
               "MW2_FPS_LIMIT=30\r\n"                               // a switch: not taken
               "  FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1  \r\n" // blanks round it, '=' inside
               "TU_DEBUG=\"noubwc,nolrz\"\n"                        // quoted
               "IR3_SHADER_DEBUG=\n"                                // empty: not set
               "MESA_VK_ABORT_ON_DEVICE_LOSS=1\n"
               "MESA_lower=1\n"                                     // not a variable name
               "PANVK_DEBUG=trace\n"                                // a PanVK build's
               "PAN_MESA_DEBUG=sync\n"                              // Panfrost's
               "BIFROST_DEBUG=\"nosched\"\n"                        // the Bifrost compiler's, quoted
               "PANVKFOO=1\n"                                       // no underscore after PAN: not PAN_, not PANVK_
               "PANIC=1\n"                                          // not a prefix of ours
               "BIFROST=1\n"
               "LD_PRELOAD=/data/evil.so\n"                         // not a driver's
               "TU_AUTOTUNE_ALGO=bandwidth\n"                       // the environment has it
               "no equals sign\n"
               "=FD_NOTHING\n";
    }
    for (const char* name : { "MW2_FPS_LIMIT", "FD_DEV_FEATURES", "TU_DEBUG", "IR3_SHADER_DEBUG",
                              "MESA_VK_ABORT_ON_DEVICE_LOSS", "MESA_lower", "LD_PRELOAD",
                              "PANVK_DEBUG", "PAN_MESA_DEBUG", "BIFROST_DEBUG", "PANVKFOO", "PANIC", "BIFROST" })
    {
#ifdef _WIN32
        _putenv_s(name, "");
#else
        unsetenv(name);
#endif
    }
    Set("TU_AUTOTUNE_ALGO", "prefer_sysmem");

    const std::string set = settings::LoadDriverVariables(file);

    Check(Get("FD_DEV_FEATURES") == "enable_tp_ubwc_flag_hint=1", "FD_DEV_FEATURES is the whole value after the first =, trimmed: " + Get("FD_DEV_FEATURES"));
    Check(Get("TU_DEBUG") == "noubwc,nolrz", "a quoted value is taken without its quotes: " + Get("TU_DEBUG"));
    Check(Get("MESA_VK_ABORT_ON_DEVICE_LOSS") == "1", "a MESA_ variable is taken");
    Check(Get("PANVK_DEBUG") == "trace", "a PANVK_ variable is taken: " + Get("PANVK_DEBUG"));
    Check(Get("PAN_MESA_DEBUG") == "sync", "a PAN_ variable is taken: " + Get("PAN_MESA_DEBUG"));
    Check(Get("BIFROST_DEBUG") == "nosched", "a BIFROST_ variable is taken, quotes removed: " + Get("BIFROST_DEBUG"));
    Check(Get("PANVKFOO") == "<unset>" && Get("PANIC") == "<unset>" && Get("BIFROST") == "<unset>",
          "a name that only begins like a prefix is not taken");
    Check(Get("TU_AUTOTUNE_ALGO") == "prefer_sysmem", "a variable the environment has keeps its value: " + Get("TU_AUTOTUNE_ALGO"));
    Check(Get("MW2_FPS_LIMIT") != "30", "an MW2_ switch is not taken from this file");
    Check(Get("LD_PRELOAD") != "/data/evil.so", "LD_PRELOAD is not taken");
    Check(Get("MESA_lower") != "1", "a name that is not upper case is not taken");
    Check(std::string(Get("IR3_SHADER_DEBUG")).empty() || Get("IR3_SHADER_DEBUG") == "<unset>", "an empty value is not set");
    Check(set == "FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1 TU_DEBUG=noubwc,nolrz MESA_VK_ABORT_ON_DEVICE_LOSS=1 PANVK_DEBUG=trace PAN_MESA_DEBUG=sync BIFROST_DEBUG=nosched",
          "the log line names what was set, in file order: " + set);

    // The one list the log's line of what the driver was opened with uses too.
    for (const char* name : { "FD_X", "TU_X", "IR3_X", "MESA_X", "PANVK_X", "PAN_X", "BIFROST_X" })
        Check(settings::IsDriverVariable(name), std::string(name) + " is a driver variable");
    for (const char* name : { "PANVK", "PAN", "BIFROST", "PANIC_X", "MW2_PAN_X", "pan_x", "PAN_x" })
        Check(!settings::IsDriverVariable(name), std::string(name) + " is not one");

    // No file: nothing set, nothing said.
    Check(settings::LoadDriverVariables(file.string() + ".missing").empty(), "a missing file sets nothing");

    // The diagnostic and experiment switches from the same kind of file
    // (settings::LoadDiagnosticSwitches): the allowlist, and the app's own
    // value winning over the file's.
    {
        const auto switches = std::filesystem::temp_directory_path() / "mw2_diagnostic_switches_test.env";
        {
            std::ofstream out(switches, std::ios::binary);
            out << "MW2_TRACE_LOOK=1\r\n"            // a trace
                   "MW2_PIXEL_RECORDS=subgroup\n"     // an experiment (mw3#38)
                   "MW2_PIXEL_UNIFORMS=0\n"
                   "MW2_DEBUG_CRASH_AT=boot\n"
                   "MW2_DUMP_FRAMES=/sdcard/frames\n"
                   "MW2_AWAY_KEEP=120\n"              // the screen-off pause's bound, shortened for a test of the end
                   "MW2_STUTTERS=1\n"                 // the app sets this one itself
                   "MW2_SHADOWS=1\n"                  // a setting of the app: not taken
                   "MW2_FPS_LIMIT=30\n"
                   "MW2_NO_AUDIO=1\n"
                   "MW2_TRACE_NET=\n"                 // empty: not set
                   "MW2_TRACE_lower=1\n"
                   "MW2_TRACEX=1\n"                   // the prefix is MW2_TRACE_
                   "LD_PRELOAD=/data/evil.so\n"
                   "FD_DEV_FEATURES=enable_tp_ubwc_flag_hint=1\n";   // a driver variable: the other loader's
        }
        for (const char* name : { "MW2_TRACE_LOOK", "MW2_PIXEL_RECORDS", "MW2_PIXEL_UNIFORMS", "MW2_DEBUG_CRASH_AT",
                                  "MW2_DUMP_FRAMES", "MW2_STUTTERS", "MW2_SHADOWS", "MW2_FPS_LIMIT", "MW2_NO_AUDIO",
                                  "MW2_AWAY_KEEP",
                                  "MW2_TRACE_NET", "MW2_TRACE_lower", "MW2_TRACEX", "LD_PRELOAD", "FD_DEV_FEATURES" })
        {
#ifdef _WIN32
            _putenv_s(name, "");
#else
            unsetenv(name);
#endif
        }
        // What the app set before the run started: a switch, and one it left empty ("off").
        Set("MW2_STUTTERS", "0");
        Set("MW2_PIXEL_UNIFORMS", "1");

        const std::string taken = settings::LoadDiagnosticSwitches(switches);
        Check(Get("MW2_TRACE_LOOK") == "1", "a MW2_TRACE_ switch is taken");
        Check(Get("MW2_PIXEL_RECORDS") == "subgroup", "a MW2_PIXEL_ switch is taken");
        Check(Get("MW2_DEBUG_CRASH_AT") == "boot", "a MW2_DEBUG_ switch is taken");
        Check(Get("MW2_DUMP_FRAMES") == "/sdcard/frames", "a MW2_DUMP_ switch is taken");
        Check(Get("MW2_AWAY_KEEP") == "120", "MW2_AWAY_KEEP is taken from the file (a phone's log said 600 s, the default, with the line in it): " + Get("MW2_AWAY_KEEP"));
        Check(env::Number("MW2_AWAY_KEEP", 600) == 120, "what away::Configure reads (env::Number) is the file's 120");
        Check(Get("MW2_PIXEL_UNIFORMS") == "1", "the app's value of a switch wins over the file's: " + Get("MW2_PIXEL_UNIFORMS"));
        Check(Get("MW2_STUTTERS") == "0", "the app's value of MW2_STUTTERS wins over the file's: " + Get("MW2_STUTTERS"));
        Check(Get("MW2_SHADOWS") == "<unset>", "MW2_SHADOWS, a setting of the app, is not taken");
        Check(Get("MW2_FPS_LIMIT") == "<unset>", "MW2_FPS_LIMIT, a setting of the app, is not taken");
        Check(Get("MW2_NO_AUDIO") == "<unset>", "MW2_NO_AUDIO, a setting of the app, is not taken");
        Check(Get("MW2_TRACE_NET") == "<unset>" || Get("MW2_TRACE_NET").empty(), "an empty value is not set");
        Check(Get("MW2_TRACE_lower") == "<unset>", "a name that is not upper case is not taken");
        Check(Get("MW2_TRACEX") == "<unset>", "MW2_TRACEX is not a MW2_TRACE_ switch");
        Check(Get("LD_PRELOAD") == "<unset>", "LD_PRELOAD is not taken by this loader either");
        Check(Get("FD_DEV_FEATURES") == "<unset>", "a driver variable is the other loader's, not this one's");
        Check(taken == "MW2_TRACE_LOOK=1 MW2_PIXEL_RECORDS=subgroup MW2_DEBUG_CRASH_AT=boot MW2_DUMP_FRAMES=/sdcard/frames MW2_AWAY_KEEP=120",
              "the log line names what was set, in file order, and not what the app had: " + taken);
        Check(settings::DiagnosticSwitchesLoaded() == taken, "the report's line is what was set");
        Check(settings::LoadDriverVariables(switches).find("MW2_") == std::string::npos, "the driver loader takes no MW2_ switch");
        // The allowlist itself.
        for (const char* name : { "MW2_TRACE_LOOK", "MW2_PIXEL_RECORDS", "MW2_DEBUG_CRASH_AT", "MW2_DUMP_FRAMES", "MW2_AWAY_KEEP",
                                  "MW2_DUMP_TEXTURES", "MW2_TIME_RENDER", "MW2_STUTTERS", "MW2_VERTEX_TEXELS",
                                  "MW2_FORCE_LEGACY_RENDERING", "MW2_NO_SHADOW", "MW2_FORCE_BC_DECOMPRESS", "MW2_MALI_FRAME_PASS",
                                  "MW2_PARALLEL_PIPELINES", "MW2_BC_ROWS", "MW2_YIELD_SLEEP_US", "MW2_SLEEP0_YIELD",
                                  "MW2_JQ_WAIT_US", "MW2_POLL_YIELD", "MW2_KNOWN_PIPELINES", "MW2_WARMUP_SPRINT",
                                  "MW2_FRAME_DRAWN", "MW2_TEXTURES_AHEAD" })
            Check(settings::IsDiagnosticSwitch(name), std::string(name) + " is a diagnostic or experiment switch");
        for (const char* name : { "MW2_SHADOWS", "MW2_FPS_LIMIT", "MW2_FULLSCREEN", "MW2_SCALE", "MW2_NO_MSAA",
                                  "MW2_DRIVER_ENV", "MW2_SERVER", "MW2_SERVER_PASSWORD", "MW2_PC_GAME", "MW2_LOG_FILE",
                                  "MW2_TEXTURE_BUDGET_MB", "MW2_UNLOCK_ALL", "MW2_BOTS", "MW2_TRACE", "MW2_", "" })
            Check(!settings::IsDiagnosticSwitch(name), std::string(name) + " is not one");
        Check(!settings::LoadDiagnosticSwitches(switches.string() + ".missing").size(), "a missing file sets nothing");
        std::filesystem::remove(switches);
    }

    std::filesystem::remove(file);
    if (g_failures == 0) std::printf("driver variables: ok\n");
    return g_failures ? 1 : 0;
}
