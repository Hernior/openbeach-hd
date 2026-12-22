#include "core/char16.h"
#include "core/config.h"

#include "core/code_page.h"
#include "game/game/start_settings.h"
#include "game/ui/display_geometry.h"
#include "core/ini_file.h"
#include "core/log.h"
#include "core/os.h"
#include "core/wide_path.h"

#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace obl::config {

namespace {

Settings g_settings;
std::filesystem::path g_path;

bool ReadBool(const std::filesystem::path& path, const char* section, const char* key, bool fallback)
{
    return ini::ReadInt(path, section, key, fallback ? 1 : 0) != 0;
}

} // namespace

void Load(const Text16& gameDirectory, bool createDefaults)
{
    const std::filesystem::path path = WidePath(gameDirectory) / game::start_settings::kFileName;
    g_path = path;
    std::error_code ec;
    if (createDefaults && !std::filesystem::exists(path, ec) && !ec && game::start_settings::CreateDefaultFile(path))
        OBL_LOG("config: created default openbeach.ini");

    g_settings.windowed = ReadBool(path, "Display", "Windowed", g_settings.windowed);
    g_settings.confineMouse = ReadBool(path, "Display", "ConfineMouse", g_settings.confineMouse);
    g_settings.maxFps = ini::ReadInt(path, "Display", "MaxFps", g_settings.maxFps);
    g_settings.showFps = !os::HasEnv("OBL_SCRIPT") && ReadBool(path, "Display", "ShowFps", false);
    if (const auto value = os::GetEnv("OBL_SHOW_FPS")) g_settings.showFps = *value == "1";
    g_settings.vsync = ReadBool(path, "Display", "VSync", false);
    g_settings.profile = ReadBool(path, "Debug", "Profile", false);
    g_settings.profileHitchMs = ini::ReadInt(path, "Debug", "ProfileHitchMs", 0);
    g_settings.profileSummarySec = ini::ReadInt(path, "Debug", "ProfileSummarySec", 10);
    g_settings.profileTraceFrames = ini::ReadInt(path, "Debug", "ProfileTraceFrames", 0);
    if (const auto value = os::GetEnv("OBL_PROFILE")) g_settings.profile = *value == "1";
    g_settings.playIntroMovie = ReadBool(path, "Intro", "PlayMovie", g_settings.playIntroMovie);
    g_settings.mods = ini::ReadString(path, "Mods", "Active", "", 1024);
    g_settings.modDev = ReadBool(path, "Mods", "Dev", false);

    // Scripted test runs (OBL_SCRIPT) must be fast and start at the first frame: no intro movie, no frame cap. The
    // user's openbeach.ini stays untouched; environment variables can opt in to pacing and the movie.
    if (os::HasEnv("OBL_SCRIPT")) {
        if (const auto dev = os::GetEnv("OBL_TEST_MOD_DEV")) g_settings.modDev = *dev == "1";
        g_settings.maxFps = 0;
        g_settings.vsync = false;
        g_settings.playIntroMovie = false;
        OBL_LOG("config: script mode, MaxFps=0 VSync=0 PlayMovie=0 unless overridden");
    }
    if (const auto replay = os::GetEnv("OBL_HEADLESS"); replay && !replay->empty()) {
        g_settings.headless = true;
        g_settings.headlessScript = os::HasEnv("OBL_SCRIPT");
        if (!g_settings.headlessScript) {
            const std::u16string wide = code_page::Utf8ToUtf16(*replay);
            g_settings.headlessReplay.assign(wide.begin(), wide.end());
        }
        g_settings.maxFps = 0;
        g_settings.vsync = false;
        g_settings.playIntroMovie = false;
        OBL_LOG("config: headless mode (%s), MaxFps=0 VSync=0 PlayMovie=0", g_settings.headlessScript ? "script" : "replay");
    }
    std::string scaleText = ini::ReadString(path, "Display", "Scale", "1", 64);
    if (const auto scale = os::GetEnv("OBL_SCALE")) scaleText = scale->size() < 64 ? *scale : std::string();
    const std::u16string scaleWide = code_page::Utf8ToUtf16(scaleText);
    const Text16 scaleValue(scaleWide.begin(), scaleWide.end());
    g_settings.scale = 1.0;
    if (!ui::ParseScale(scaleValue.c_str(), &g_settings.scale)) OBL_LOG("config: invalid Scale, using 1");
    g_settings.rendererBackend = ini::ReadString(path, "Display", "RendererBackend", "auto", 64);
    if (const auto value = os::GetEnv("OBL_RENDERER_BACKEND")) g_settings.rendererBackend = *value;
    if (os::HasEnv("OBL_SCRIPT") && !os::HasEnv("OBL_RENDERER_BACKEND")) g_settings.rendererBackend = "auto";
    if (!ValidRendererBackend(g_settings.rendererBackend)) {
        OBL_LOG("config: invalid RendererBackend, using auto");
        g_settings.rendererBackend = "auto";
    }
    std::string filterText = ini::ReadString(path, "Display", "PresentFilter", "auto", 64);
    if (const auto value = os::GetEnv("OBL_PRESENT_FILTER")) filterText = *value;
    const auto filter = ParsePresentFilter(filterText);
    g_settings.presentFilter = filter.value_or(PresentFilter::Automatic);
    if (!filter) OBL_LOG("config: invalid PresentFilter, using auto");
    // Scripted reference runs retain their original presentation unless explicitly opted in.
    std::string hud = ini::ReadString(path, "Display", "HudScale", "auto", 64);
    if (os::HasEnv("OBL_SCRIPT")) hud = "100";
    if (const auto value = os::GetEnv("OBL_HUD_SCALE")) hud = *value;
    const auto hudScale = ParseHudScale(hud);
    g_settings.hudScale = hudScale.value_or(0);
    if (!hudScale) OBL_LOG("config: invalid HudScale, using auto");
    std::string menu = ini::ReadString(path, "Display", "MenuScale", "inherit", 64);
    if (os::HasEnv("OBL_SCRIPT")) menu = "inherit";
    if (const auto value = os::GetEnv("OBL_MENU_SCALE")) menu = *value;
    g_settings.menuScale = menu == "inherit" ? -1 : ParseHudScale(menu).value_or(-1);
    std::string zoom = ini::ReadString(path, "Display", "ZoomFilter", "adaptive", 64);
    if (os::HasEnv("OBL_SCRIPT")) zoom = "legacy"; // keep existing image-reference runs stable
    if (const auto value = os::GetEnv("OBL_ZOOM_FILTER")) zoom = *value;
    const auto zoomMode = zoom_filter::Parse(zoom);
    g_settings.zoomFilter = zoomMode.value_or(zoom_filter::Mode::Adaptive);
    if (!zoomMode) OBL_LOG("config: invalid ZoomFilter, using adaptive");
    std::string wheel = ini::ReadString(path, "Display", "WheelZoom", "1", 64);
    if (const auto value = os::GetEnv("OBL_WHEEL_ZOOM")) wheel = *value;
    const auto wheelMode = ParseWheelZoomMode(wheel);
    g_settings.wheelZoomUnits = WheelZoomUnits(wheelMode.value_or(WheelZoomMode::Normal));
    g_settings.wheelZoom = g_settings.wheelZoomUnits != 0;
    g_settings.hdFonts = !os::HasEnv("OBL_SCRIPT") && ReadBool(path, "Display", "HdFonts", true);
    if (const auto value = os::GetEnv("OBL_HD_FONTS")) g_settings.hdFonts = *value == "1";
    g_settings.hdEffects = !os::HasEnv("OBL_SCRIPT") && ReadBool(path, "Display", "HdEffects", true);
    if (const auto value = os::GetEnv("OBL_HD_EFFECTS")) g_settings.hdEffects = *value == "1";
    g_settings.sceneFilter = !os::HasEnv("OBL_SCRIPT") && ReadBool(path, "Display", "SceneFilter", true);
    if (const auto value = os::GetEnv("OBL_SCENE_FILTER")) g_settings.sceneFilter = *value == "1";
    g_settings.extendedZoom = !os::HasEnv("OBL_SCRIPT") && ini::ReadString(path, "Display", "ExtendedZoom", "1", 64) != "0";
    if (const auto value = os::GetEnv("OBL_EXTENDED_ZOOM")) g_settings.extendedZoom = *value == "1";
    g_settings.smoothWheelZoom = !os::HasEnv("OBL_SCRIPT") && ReadBool(path, "Display", "SmoothWheelZoom", true);
    if (const auto value = os::GetEnv("OBL_SMOOTH_WHEEL_ZOOM")) g_settings.smoothWheelZoom = *value == "1";
    if (!wheelMode) OBL_LOG("config: invalid WheelZoom, using normal");
    if (const auto value = os::GetEnv("OBL_WINDOWED")) g_settings.windowed = std::atoi(value->c_str()) != 0;
    if (const auto value = os::GetEnv("OBL_MAXFPS")) g_settings.maxFps = std::atoi(value->c_str());
    if (const auto value = os::GetEnv("OBL_VSYNC")) g_settings.vsync = std::atoi(value->c_str()) != 0;
    if (const auto value = os::GetEnv("OBL_PLAYMOVIE")) g_settings.playIntroMovie = std::atoi(value->c_str()) != 0;
    if (const auto value = os::GetEnv("OBL_CONFINEMOUSE")) g_settings.confineMouse = std::atoi(value->c_str()) != 0;
    OBL_LOG("config: Windowed=%d ConfineMouse=%d Scale=%g MaxFps=%d VSync=%d PlayMovie=%d", g_settings.windowed, g_settings.confineMouse,
            g_settings.scale, g_settings.maxFps, g_settings.vsync, g_settings.playIntroMovie);
}

const Settings& Get()
{
    return g_settings;
}

void SetWindowed(bool windowed)
{
    g_settings.windowed = windowed;
    // A scripted run leaves the player's file alone.
    if (g_path.empty() || os::HasEnv("OBL_SCRIPT")) return;
    if (!ini::WriteString(g_path, "Display", "Windowed", windowed ? "1" : "0")) OBL_LOG("config: could not store Windowed");
}

} // namespace obl::config
