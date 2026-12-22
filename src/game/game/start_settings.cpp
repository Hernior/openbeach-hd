#include "game/game/start_settings.h"

#include "core/char16.h"
#include "core/code_page.h"
#include "core/ini_file.h"
#include "core/pack_path.h"
#include "game/game/settings_ini.h"
#include "game/tables/text_load.h"
#include "game/ui/display_geometry.h"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <system_error>

namespace obl::game::start_settings {

namespace {

namespace fs = std::filesystem;

// The commented default openbeach.ini, with MaxFps at the build's own default (config::kDefaultMaxFps): 60 on the desktop,
// match display in the browser build.
std::string MakeDefaultFile()
{
    std::string text = "; OpenBeach settings (read at start-up)\r\n"
                       "\r\n"
                       "[Display]\r\n"
                       "; 1 = window 800x600 (movable, alt-tab friendly), 0 = borderless fullscreen on the monitor\r\n"
                       "; Alt+Enter switches between the two and stores the choice here\r\n"
                       "Windowed=1\r\n"
                       "; 1 = in gameplay keep the mouse in the active game window, so the screen edge scrolls the map;\r\n"
                       "; Alt+Tab or the options (Esc) let it go, 0 = the mouse leaves the window freely\r\n"
                       "ConfineMouse=1\r\n"
                       "; window size multiplier (1..4, decimals allowed), capped at the monitor size\r\n"
                       "Scale=1\r\n"
                       "; display sampling: auto, nearest (crisp pixels), linear (smooth)\r\n"
                       "PresentFilter=auto\r\n"
                       "; interface size: auto, 100, 125, 150, 175, 200 or 250 percent\r\n"
                       "HudScale=auto\r\n"
                       "; menu size: inherit, auto, or an independent percentage\r\n"
                       "MenuScale=inherit\r\n"
                       "; mouse wheel zoom: 0 off, 1 normal, 2 precise (two notches), 3 fast (half notch)\r\n"
                       "WheelZoom=1\r\n"
                       "; intermediate map wheel zoom: 1 enabled, 0 native steps only\r\n"
                       "ExtendedZoom=1\r\n"
                       "; world zoom-in sampling: adaptive, nearest, legacy\r\n"
                       "ZoomFilter=adaptive\r\n"
                       "HdFonts=1\r\n"
                       "SceneFilter=1\r\n"
                       "; show actual frame rate and CPU render time in gameplay\r\n"
                       "ShowFps=0\r\n"
                       "; frame rate cap, -1 = match the display refresh rate, 0 = no frame cap\r\n"
                       "MaxFps=";
    text += std::to_string(config::kDefaultMaxFps);
    text += "\r\n"
            "; 1 = synchronize presentation with the display refresh, 0 = off\r\n"
            "VSync=0\r\n"
            "\r\n"
            "[Intro]\r\n"
            "; 1 = play the Eidos intro movie (in the game window when Windowed=1), 0 = skip it\r\n"
            "PlayMovie=1\r\n"
            "\r\n"
            "[Debug]\r\n"
            "; Enable the frame profiler. A positive trace length saves the first frames as JSON.\r\n"
            "Profile=0\r\n"
            "ProfileHitchMs=0\r\n"
            "ProfileSummarySec=10\r\n"
            "ProfileTraceFrames=0\r\n"
            "\r\n"
            "[Launcher]\r\n"
            "; 1 = show the settings window before the game starts, 0 = start the game at once\r\n"
            "; (OpenBeach --settings shows the window once more)\r\n"
            "ShowSettings=1\r\n"
            "; 1 = choose the monitor resolution each time Play is pressed, 0 = use the saved game resolution\r\n"
            "AutoResolution=0\r\n";
    return text;
}

constexpr const char* kLanguageNames[] = {"English", "French", "Italian", "German", "Spanish", "Polish"};
static_assert(std::size(kLanguageNames) == text_load::kLanguageCount);

bool ReadBool(const fs::path& path, const char* section, const char* key, bool fallback)
{
    return ini::ReadInt(path, section, key, fallback ? 1 : 0) != 0;
}

// The requested language as the game reads it (settings::LoadMain): nothing counts without the main section's Version.
unsigned ReadLanguage(const fs::path& path)
{
    if (ini::ReadString(path, settings::kMainSection, "Version", settings::kMissing, settings::kMainBuffer) != settings::kMainVersion)
        return 0;
    const std::string text = ini::ReadString(path, "Language", "Language", settings::kMissing, settings::kMainBuffer);
    if (text == settings::kMissing) return 0;
    const int index = std::atoi(text.c_str());
    return index >= 0 && static_cast<unsigned>(index) < text_load::kLanguageCount ? static_cast<unsigned>(index) : 0;
}

double ReadScale(const fs::path& path)
{
    const std::u16string wide = code_page::Utf8ToUtf16(ini::ReadString(path, "Display", "Scale", "1", 64));
    const Text16 text(wide.begin(), wide.end());
    double scale = 1.0;
    return ui::ParseScale(text.c_str(), &scale) ? scale : 1.0;
}

std::string Number(double value)
{
    return settings_schema::NumberText(value);
}

using settings_schema::Field;
using settings_schema::Kind;

Field Toggle(const char* key, bool on)
{
    Field field;
    field.id = key;
    field.kind = Kind::Toggle;
    field.defaultValue = on ? "1" : "0";
    return field;
}

Field Choice(const char* key, std::vector<settings_schema::Option> options, std::string defaultValue, bool zeroLast = false)
{
    Field field;
    field.id = key;
    field.kind = Kind::Choice;
    field.options = std::move(options);
    field.defaultValue = defaultValue;
    field.zeroLast = zeroLast;
    return field;
}

struct EngineSetting {
    Field field;
    const char* section;
};

const std::vector<EngineSetting>& EngineSettings()
{
    static const std::vector<EngineSetting> settings = {
            {Toggle("Windowed", true), "Display"},
            // The sizes the window offers ([Display] Scale is 1..4; the game accepts decimals, so any other value stays selectable).
            {Choice("Scale", {{"1", "1x"}, {"1.5", "1.5x"}, {"2", "2x"}, {"2.5", "2.5x"}, {"3", "3x"}, {"3.5", "3.5x"}, {"4", "4x"}}, "1"),
                    "Display"},
            {Choice("PresentFilter", {{"auto", "Automatic"}, {"nearest", "Crisp"}, {"linear", "Smooth"}}, "auto"), "Display"},
            {Choice("HudScale",
                     {{"auto", "Automatic"}, {"100", "100%"}, {"125", "125%"}, {"150", "150%"}, {"175", "175%"}, {"200", "200%"},
                             {"250", "250%"}},
                     "auto"),
                    "Display"},
            {Choice("WheelZoom", {{"0", "Off"}, {"1", "Normal"}, {"2", "Precise"}, {"3", "Fast"}}, "1"), "Display"},
            {Choice("ZoomFilter", {{"adaptive", "Adaptive"}, {"nearest", "Crisp"}, {"legacy", "Legacy"}}, "adaptive"), "Display"},
            {Toggle("ConfineMouse", true), "Display"},
            {Choice("MaxFps",
                     {{std::to_string(config::kMatchDisplayFps), "match display"}, {"30", "30 fps"}, {"60", "60 fps"}, {"75", "75 fps"},
                             {"120", "120 fps"}, {"144", "144 fps"}, {"240", "240 fps"}, {"0", "unlimited"}},
                     std::to_string(config::kDefaultMaxFps), true),
                    "Display"},
            {Toggle("VSync", false), "Display"},
            {Toggle("PlayMovie", true), "Intro"},
            {Toggle("ShowSettings", true), "Launcher"},
            {Choice("MenuScale", {{"inherit", "Follow HUD"}, {"auto", "Automatic"}, {"100", "100%"}, {"125", "125%"},
                     {"150", "150%"}, {"175", "175%"}, {"200", "200%"}, {"250", "250%"}}, "inherit"), "Display"},
            {Toggle("HdFonts", true), "Display"},
            {Toggle("SceneFilter", true), "Display"},
            {Toggle("ShowFps", false), "Display"},
    };
    return settings;
}

} // namespace

const std::string& DefaultFile()
{
    static const std::string text = MakeDefaultFile();
    return text;
}

const settings_schema::Field& EngineField(Setting setting)
{
    return EngineSettings()[static_cast<size_t>(setting)].field;
}

const char* EngineSection(Setting setting)
{
    return EngineSettings()[static_cast<size_t>(setting)].section;
}

std::string Get(const Values& v, Setting setting)
{
    switch (setting) {
    case Windowed: return v.windowed ? "1" : "0";
    case Scale: return Number(v.scale);
    case PresentFilter: return config::PresentFilterName(v.presentFilter);
    case HudScale: return config::HudScaleName(v.hudScale);
    case WheelZoom: return std::to_string(static_cast<int>(v.wheelZoom));
    case ZoomFilter: return zoom_filter::Name(v.zoomFilter);
    case ConfineMouse: return v.confineMouse ? "1" : "0";
    case MaxFps: return std::to_string(v.maxFps);
    case VSync: return v.vsync ? "1" : "0";
    case PlayMovie: return v.playMovie ? "1" : "0";
    case MenuScale: return v.menuScale < 0 ? "inherit" : config::HudScaleName(v.menuScale);
    case HdFonts: return v.hdFonts ? "1" : "0";
    case SceneFilter: return v.sceneFilter ? "1" : "0";
    case ShowFps: return v.showFps ? "1" : "0";
    default: return v.showAtStart ? "1" : "0";
    }
}

void Set(Values& v, Setting setting, std::string_view canonical)
{
    const auto canonicalValue = settings_schema::Canonical(EngineField(setting), canonical);
    // A value of the file that the window does not offer (Scale=1.75) is not an option but still a value.
    const std::string text(canonicalValue ? *canonicalValue : std::string(canonical));
    const bool on = settings_schema::IsOn(text);
    switch (setting) {
    case Windowed: v.windowed = on; break;
    case Scale: v.scale = std::atof(text.c_str()); break;
    case PresentFilter: v.presentFilter = config::ParsePresentFilter(text).value_or(v.presentFilter); break;
    case HudScale: v.hudScale = config::ParseHudScale(text).value_or(v.hudScale); break;
    case WheelZoom: v.wheelZoom = config::ParseWheelZoomMode(text).value_or(v.wheelZoom); break;
    case ZoomFilter: v.zoomFilter = zoom_filter::Parse(text).value_or(v.zoomFilter); break;
    case ConfineMouse: v.confineMouse = on; break;
    case MaxFps: v.maxFps = std::atoi(text.c_str()); break;
    case VSync: v.vsync = on; break;
    case PlayMovie: v.playMovie = on; break;
    case MenuScale: v.menuScale = text == "inherit" ? -1 : config::ParseHudScale(text).value_or(v.menuScale); break;
    case HdFonts: if (canonicalValue) v.hdFonts = on; break;
    case SceneFilter: if (canonicalValue) v.sceneFilter = on; break;
    case ShowFps: if (canonicalValue) v.showFps = on; break;
    default: v.showAtStart = on; break;
    }
}

QualityPreset ActivePreset(const Values& v)
{
    if (!v.hdFonts) return QualityPreset::Custom;
    if (v.presentFilter == config::PresentFilter::Nearest && v.zoomFilter == zoom_filter::Mode::Nearest && !v.sceneFilter)
        return QualityPreset::Performance;
    if (v.presentFilter == config::PresentFilter::Automatic && v.zoomFilter == zoom_filter::Mode::Adaptive)
        return v.sceneFilter ? QualityPreset::Quality : QualityPreset::Balanced;
    return QualityPreset::Custom;
}

void ApplyPreset(Values& v, QualityPreset preset)
{
    if (preset == QualityPreset::Custom) return;
    v.hdFonts = true;
    v.sceneFilter = preset == QualityPreset::Quality;
    v.presentFilter = preset == QualityPreset::Performance ? config::PresentFilter::Nearest : config::PresentFilter::Automatic;
    v.zoomFilter = preset == QualityPreset::Performance ? zoom_filter::Mode::Nearest : zoom_filter::Mode::Adaptive;
}

bool CreateDefaultFile(const fs::path& path)
{
    std::error_code error;
    if (fs::exists(path, error) || error) return !error;
    std::ofstream out(path, std::ios::binary);
    const std::string& text = DefaultFile();
    return static_cast<bool>(out.write(text.data(), static_cast<std::streamsize>(text.size())));
}

Values Load(const fs::path& gameDir, const fs::path& pack)
{
    Values values;
    const fs::path file = gameDir / kFileName;
    values.windowed = ReadBool(file, "Display", "Windowed", values.windowed);
    values.confineMouse = ReadBool(file, "Display", "ConfineMouse", values.confineMouse);
    values.scale = ReadScale(file);
    const fs::path main = gameDir / settings::kIniFileName;
    if (!ReadBool(file, "Launcher", "AutoResolution", false) &&
            ini::ReadString(main, settings::kMainSection, "Version", settings::kMissing, settings::kMainBuffer) == settings::kMainVersion) {
        const int width = ini::ReadInt(main, settings::kVideoSection, "ResWidth", 0);
        const int height = ini::ReadInt(main, settings::kVideoSection, "ResHeight", 0);
        if (width >= 640 && height >= 480) values.resolution = std::to_string(width) + "x" + std::to_string(height);
    }
    const auto filter = config::ParsePresentFilter(ini::ReadString(file, "Display", "PresentFilter", "auto", 64));
    values.presentFilter = filter.value_or(config::PresentFilter::Automatic);
    values.hudScale = config::ParseHudScale(ini::ReadString(file, "Display", "HudScale", "auto", 64)).value_or(0);
    const auto menu = ini::ReadString(file, "Display", "MenuScale", "inherit", 64);
    values.menuScale = menu == "inherit" ? -1 : config::ParseHudScale(menu).value_or(-1);
    values.hdFonts = ReadBool(file, "Display", "HdFonts", true);
    values.sceneFilter = ReadBool(file, "Display", "SceneFilter", true);
    values.showFps = ReadBool(file, "Display", "ShowFps", false);
    values.wheelZoom = config::ParseWheelZoomMode(ini::ReadString(file, "Display", "WheelZoom", "1", 64))
                               .value_or(config::WheelZoomMode::Normal);
    values.zoomFilter =
            zoom_filter::Parse(ini::ReadString(file, "Display", "ZoomFilter", "adaptive", 64)).value_or(zoom_filter::Mode::Adaptive);
    values.maxFps = ini::ReadInt(file, "Display", "MaxFps", values.maxFps);
    values.vsync = ReadBool(file, "Display", "VSync", values.vsync);
    values.playMovie = ReadBool(file, "Intro", "PlayMovie", values.playMovie);
    values.showAtStart = ReadBool(file, "Launcher", "ShowSettings", values.showAtStart);

    for (unsigned index = 0; index < text_load::kLanguageCount; ++index)
        if (fs::is_regular_file(pack_path::Resolve(pack, text_load::PackPath(text_load::LanguageCode(index)))))
            values.languages.push_back(index);
    // The game's own start-up choice, so the window names the language the player will see.
    unsigned language = ReadLanguage(gameDir / settings::kIniFileName);
    std::string notice, error;
    text_load::LanguageSelection selection;
    if (selection.Select(pack, language, notice, error, text_load::PackLanguage(pack))) values.language = language;
    return values;
}

bool Save(const fs::path& gameDir, const Values& before, const Values& after)
{
    bool written = true;
    const fs::path file = gameDir / kFileName;
    const auto put = [&](const fs::path& path, const char* section, const char* key, const std::string& value) {
        written &= ini::WriteString(path, section, key, value);
    };
    const auto flag = [](bool value) { return std::string(value ? "1" : "0"); };
    if (after.windowed != before.windowed || after.scale != before.scale || after.presentFilter != before.presentFilter ||
            after.hudScale != before.hudScale || after.menuScale != before.menuScale || after.hdFonts != before.hdFonts ||
            after.sceneFilter != before.sceneFilter || after.wheelZoom != before.wheelZoom || after.zoomFilter != before.zoomFilter ||
            after.confineMouse != before.confineMouse || after.maxFps != before.maxFps ||
            after.vsync != before.vsync || after.playMovie != before.playMovie || after.showAtStart != before.showAtStart)
        written &= CreateDefaultFile(file);
    if (after.windowed != before.windowed) put(file, "Display", "Windowed", flag(after.windowed));
    if (after.confineMouse != before.confineMouse) put(file, "Display", "ConfineMouse", flag(after.confineMouse));
    if (after.scale != before.scale) put(file, "Display", "Scale", Number(after.scale));
    if (after.presentFilter != before.presentFilter)
        put(file, "Display", "PresentFilter", config::PresentFilterName(after.presentFilter));
    if (after.hudScale != before.hudScale) put(file, "Display", "HudScale", config::HudScaleName(after.hudScale));
    if (after.menuScale != before.menuScale) put(file, "Display", "MenuScale", Get(after, MenuScale));
    if (after.hdFonts != before.hdFonts) put(file, "Display", "HdFonts", flag(after.hdFonts));
    if (after.sceneFilter != before.sceneFilter) put(file, "Display", "SceneFilter", flag(after.sceneFilter));
    if (after.showFps != before.showFps) put(file, "Display", "ShowFps", flag(after.showFps));
    if (after.wheelZoom != before.wheelZoom) put(file, "Display", "WheelZoom", Get(after, WheelZoom));
    if (after.zoomFilter != before.zoomFilter) put(file, "Display", "ZoomFilter", Get(after, ZoomFilter));
    if (after.maxFps != before.maxFps) put(file, "Display", "MaxFps", std::to_string(after.maxFps));
    if (after.vsync != before.vsync) put(file, "Display", "VSync", flag(after.vsync));
    if (after.playMovie != before.playMovie) put(file, "Intro", "PlayMovie", flag(after.playMovie));
    if (after.showAtStart != before.showAtStart) put(file, "Launcher", "ShowSettings", flag(after.showAtStart));

    if (after.language != before.language) {
        const fs::path main = gameDir / settings::kIniFileName;
        if (ini::ReadString(main, settings::kMainSection, "Version", settings::kMissing, settings::kMainBuffer) != settings::kMainVersion)
            put(main, settings::kMainSection, "Version", settings::kMainVersion);
        put(main, "Language", "Language", std::to_string(after.language));
    }
    return written;
}

std::vector<std::string> ResolutionChoices(ui::DisplaySize monitor)
{
    std::vector<std::string> choices{"auto"};
    if (monitor.cx < 640 || monitor.cy < 480) return choices;
    for (const auto size : ui::ResolutionListSizes(monitor, ui::ResolutionScheme::Desktop))
        choices.push_back(std::to_string(size.cx) + "x" + std::to_string(size.cy));
    return choices;
}

bool SaveResolution(const fs::path& gameDir, std::string_view choice, ui::DisplaySize monitor)
{
    const auto choices = ResolutionChoices(monitor);
    // No trustworthy monitor size: leave the existing game resolution untouched.
    if (choices.size() == 1) return true;
    const auto found = std::find(choices.begin(), choices.end(), choice);
    if (found == choices.end()) return false;
    const bool automatic = found == choices.begin();
    ui::DisplaySize selected = monitor;
    if (!automatic) {
        const auto sizes = ui::ResolutionListSizes(monitor, ui::ResolutionScheme::Desktop);
        selected = sizes[static_cast<size_t>(found - choices.begin() - 1)];
    }
    const fs::path file = gameDir / kFileName;
    const fs::path main = gameDir / settings::kIniFileName;
    bool written = true;
    if (ini::ReadString(main, settings::kMainSection, "Version", settings::kMissing, settings::kMainBuffer) != settings::kMainVersion)
        written &= ini::WriteString(main, settings::kMainSection, "Version", settings::kMainVersion);
    if (ini::ReadInt(main, settings::kVideoSection, "ResWidth", 0) != selected.cx)
        written &= ini::WriteString(main, settings::kVideoSection, "ResWidth", std::to_string(selected.cx));
    if (ini::ReadInt(main, settings::kVideoSection, "ResHeight", 0) != selected.cy)
        written &= ini::WriteString(main, settings::kVideoSection, "ResHeight", std::to_string(selected.cy));
    if (written && ReadBool(file, "Launcher", "AutoResolution", false) != automatic) {
        written &= CreateDefaultFile(file);
        written &= ini::WriteString(file, "Launcher", "AutoResolution", automatic ? "1" : "0");
    }
    return written;
}

const char* LanguageName(unsigned index)
{
    return kLanguageNames[index < std::size(kLanguageNames) ? index : 0];
}

} // namespace obl::game::start_settings
