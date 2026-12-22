// The settings window's model (src/game/game/start_settings.h): what it reads from openbeach.ini and BeachLife.ini, and that it
// writes only what the player changed, in the form the game reads back.

#include "unit_test.h"

#include "core/ini_file.h"
#include "game/game/start_settings.h"
#include "temp_dir.h"

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

using namespace obl;
namespace settings = obl::game::start_settings;

namespace {

namespace fs = std::filesystem;

void WriteFile(const fs::path& path, const std::string& text)
{
    fs::create_directories(path.parent_path());
    std::ofstream(path, std::ios::binary) << text;
}

std::string ReadFile(const fs::path& path)
{
    std::ifstream in(path, std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// A game directory with a pack imported in `language` that has the tables `tables` (language codes).
fs::path MakePack(const fs::path& gameDir, const std::string& language, std::initializer_list<const char*> tables)
{
    const fs::path pack = gameDir / "packs" / "base";
    WriteFile(pack / "pack.json", "{\"language\": \"" + language + "\"}");
    for (const char* table : tables) WriteFile(pack / "text" / (std::string(table) + ".json"), "{}");
    return pack;
}

} // namespace

OBL_TEST_CASE("start settings: a fresh game directory gives the defaults and the game's language")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "pl", {"en", "pl"});
    const settings::Values values = settings::Load(dir.path, pack);
    OBL_CHECK_EQ(values.languages.size(), 2u);
    OBL_CHECK_EQ(values.languages[0], 0u);
    OBL_CHECK_EQ(values.languages[1], 5u);
    // No BeachLife.ini: the game requests English, which this pack has.
    OBL_CHECK_EQ(values.language, 0u);
    // A pack without English: the game takes the language the copy was imported in.
    const fs::path polish = MakePack(dir.path / "polish", "pl", {"it", "pl"});
    OBL_CHECK_EQ(settings::Load(dir.path / "polish", polish).language, 5u);
    OBL_CHECK(values.windowed);
    OBL_CHECK(values.confineMouse);
    OBL_CHECK(values.playMovie);
    OBL_CHECK(!values.vsync);
    OBL_CHECK(values.showAtStart);
    OBL_CHECK_EQ(values.maxFps, config::kDefaultMaxFps); // 60 on the desktop, match display in the browser build
    OBL_CHECK(values.scale == 1.0);
    OBL_CHECK(values.presentFilter == config::PresentFilter::Automatic);
    OBL_CHECK_EQ(values.hudScale, 0);
    OBL_CHECK(values.wheelZoom == config::WheelZoomMode::Normal);
    OBL_CHECK(values.zoomFilter == zoom_filter::Mode::Adaptive);
    // Reading writes nothing.
    OBL_CHECK(!fs::exists(dir.path / settings::kFileName));
    OBL_CHECK(!fs::exists(dir.path / "BeachLife.ini"));
}

OBL_TEST_CASE("start settings: an unchanged window writes no file")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "en", {"en"});
    const settings::Values values = settings::Load(dir.path, pack);
    OBL_CHECK(settings::Save(dir.path, values, values));
    OBL_CHECK(!fs::exists(dir.path / settings::kFileName));
    OBL_CHECK(!fs::exists(dir.path / "BeachLife.ini"));
}

OBL_TEST_CASE("start settings: a change creates the commented openbeach.ini and the game reads it")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "en", {"en"});
    const settings::Values before = settings::Load(dir.path, pack);
    settings::Values after = before;
    after.windowed = false;
    after.scale = 2.5;
    after.presentFilter = config::PresentFilter::Linear;
    after.hudScale = 175;
    after.wheelZoom = config::WheelZoomMode::Precise;
    after.zoomFilter = zoom_filter::Mode::Nearest;
    after.maxFps = config::kMatchDisplayFps;
    after.vsync = true;
    after.showAtStart = false;
    OBL_REQUIRE(settings::Save(dir.path, before, after));
    const std::string text = ReadFile(dir.path / settings::kFileName);
    // The comments of the default file stay, so the file explains itself to a player who opens it.
    OBL_CHECK(text.find("; Alt+Enter switches between the two") != std::string::npos);
    OBL_CHECK(text.find("Windowed=0\r\n") != std::string::npos);
    OBL_CHECK(text.find("Scale=2.5\r\n") != std::string::npos);
    OBL_CHECK(text.find("PresentFilter=linear\r\n") != std::string::npos);
    OBL_CHECK(text.find("HudScale=175\r\n") != std::string::npos);
    OBL_CHECK(text.find("WheelZoom=2\r\n") != std::string::npos);
    OBL_CHECK(text.find("ZoomFilter=nearest\r\n") != std::string::npos);
    OBL_CHECK(text.find("MaxFps=-1\r\n") != std::string::npos);
    OBL_CHECK(text.find("VSync=1\r\n") != std::string::npos);
    OBL_CHECK(text.find("ShowSettings=0\r\n") != std::string::npos);
    OBL_CHECK(text.find("PlayMovie=1\r\n") != std::string::npos);
    OBL_CHECK(settings::Load(dir.path, pack) == after);
    // The language did not change: BeachLife.ini is the game's, left alone.
    OBL_CHECK(!fs::exists(dir.path / "BeachLife.ini"));
}

OBL_TEST_CASE("start settings: a language change writes BeachLife.ini as the game reads it")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "en", {"en", "de"});
    const settings::Values before = settings::Load(dir.path, pack);
    OBL_CHECK_EQ(before.language, 0u);
    settings::Values after = before;
    after.language = 3;
    OBL_REQUIRE(settings::Save(dir.path, before, after));
    const fs::path main = dir.path / "BeachLife.ini";
    // Without Version the game reads nothing of the file (settings::LoadMain).
    OBL_CHECK_EQ(ini::ReadString(main, "Beach Life Options", "Version", "", 16), std::string("1"));
    OBL_CHECK_EQ(ini::ReadInt(main, "Language", "Language", -1), 3);
    OBL_CHECK_EQ(settings::Load(dir.path, pack).language, 3u);
}

OBL_TEST_CASE("start settings: a language change keeps the rest of an existing BeachLife.ini")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "en", {"en", "fr"});
    WriteFile(dir.path / "BeachLife.ini", "[Beach Life Options]\r\nVersion=1\r\n[Language]\r\nLanguage=0\r\n[Video]\r\nResWidth=1024\r\n");
    const settings::Values before = settings::Load(dir.path, pack);
    settings::Values after = before;
    after.language = 1;
    OBL_REQUIRE(settings::Save(dir.path, before, after));
    OBL_CHECK_EQ(ReadFile(dir.path / "BeachLife.ini"),
            std::string("[Beach Life Options]\r\nVersion=1\r\n[Language]\r\nLanguage=1\r\n[Video]\r\nResWidth=1024\r\n"));
}

OBL_TEST_CASE("start settings: a requested language the pack lacks shows the game's fallback")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "it", {"en", "it"});
    WriteFile(dir.path / "BeachLife.ini", "[Beach Life Options]\r\nVersion=1\r\n[Language]\r\nLanguage=5\r\n");
    OBL_CHECK_EQ(settings::Load(dir.path, pack).language, 2u);
    // A file without Version is not read by the game, so its language does not count either: English, the default.
    WriteFile(dir.path / "BeachLife.ini", "[Language]\r\nLanguage=2\r\n");
    OBL_CHECK_EQ(settings::Load(dir.path, pack).language, 0u);
}

OBL_TEST_CASE("start settings: the default file is created once, never replaced")
{
    test::TempPath dir("obl-start-settings");
    fs::create_directories(dir.path);
    OBL_REQUIRE(settings::CreateDefaultFile(dir.path / settings::kFileName));
    const std::string text = ReadFile(dir.path / settings::kFileName);
    OBL_CHECK_EQ(text, settings::DefaultFile());
    OBL_CHECK_EQ(ini::ReadInt(dir.path / settings::kFileName, "Launcher", "ShowSettings", -1), 1);
    // An existing file is never replaced.
    WriteFile(dir.path / settings::kFileName, "[Display]\r\nWindowed=0\r\n");
    OBL_CHECK(settings::CreateDefaultFile(dir.path / settings::kFileName));
    OBL_CHECK_EQ(ReadFile(dir.path / settings::kFileName), std::string("[Display]\r\nWindowed=0\r\n"));
}

OBL_TEST_CASE("start settings: unknown graphics filters fall back to automatic without rewriting the file")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "en", {"en"});
    const fs::path file = dir.path / settings::kFileName;
    const std::string original = "[Display]\r\nPresentFilter=unknown\r\n";
    WriteFile(file, original);
    const auto before = settings::Load(dir.path, pack);
    OBL_CHECK(before.presentFilter == config::PresentFilter::Automatic);
    OBL_CHECK_EQ(ReadFile(file), original);
    auto after = before;
    settings::Set(after, settings::PresentFilter, "nearest");
    OBL_REQUIRE(settings::Save(dir.path, before, after));
    OBL_CHECK(settings::Load(dir.path, pack).presentFilter == config::PresentFilter::Nearest);
    settings::Set(after, settings::PresentFilter, "invalid");
    OBL_CHECK(after.presentFilter == config::PresentFilter::Nearest);
}

OBL_TEST_CASE("start settings: automatic resolution follows the monitor and manual resolution is saved")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "en", {"en"});
    const fs::path main = dir.path / "BeachLife.ini";
    OBL_REQUIRE(settings::SaveResolution(dir.path, "auto", {1920, 1080}));
    OBL_CHECK_EQ(ini::ReadInt(main, "Video", "ResWidth", 0), 1920);
    OBL_CHECK_EQ(ini::ReadInt(main, "Video", "ResHeight", 0), 1080);
    OBL_CHECK_EQ(settings::Load(dir.path, pack).resolution, std::string("auto"));
    OBL_REQUIRE(settings::SaveResolution(dir.path, "auto", {2560, 1440}));
    OBL_CHECK_EQ(ini::ReadInt(main, "Video", "ResWidth", 0), 2560);
    OBL_REQUIRE(settings::SaveResolution(dir.path, "1280x720", {1920, 1080}));
    OBL_CHECK_EQ(settings::Load(dir.path, pack).resolution, std::string("1280x720"));
    OBL_CHECK_EQ(ini::ReadInt(main, "Video", "ResHeight", 0), 720);
    OBL_CHECK(!settings::SaveResolution(dir.path, "3840x2160", {1920, 1080}));
    OBL_CHECK(settings::SaveResolution(dir.path, "auto", {}));
    OBL_CHECK_EQ(settings::Load(dir.path, pack).resolution, std::string("1280x720"));
}

OBL_TEST_CASE("start settings: invalid UI scale falls back without changing the file")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "en", {"en"});
    const fs::path file = dir.path / settings::kFileName;
    WriteFile(file, "[Display]\r\nHudScale=999\r\nScale=2\r\n");
    const auto before = settings::Load(dir.path, pack);
    OBL_CHECK_EQ(before.hudScale, 0);
    auto after = before;
    settings::Set(after, settings::HudScale, "125");
    OBL_CHECK_EQ(after.hudScale, 125);
    settings::Set(after, settings::HudScale, "invalid");
    OBL_CHECK_EQ(after.hudScale, 125);
    OBL_REQUIRE(settings::Save(dir.path, before, after));
    OBL_CHECK_EQ(settings::Load(dir.path, pack).hudScale, 125);
    OBL_CHECK_EQ(ini::ReadInt(file, "Display", "Scale", 0), 2);
    settings::Set(after, settings::HudScale, "auto");
    OBL_REQUIRE(settings::Save(dir.path, settings::Load(dir.path, pack), after));
    OBL_CHECK_EQ(settings::Load(dir.path, pack).hudScale, 0);
}

OBL_TEST_CASE("start settings: graphics presets and independent menu settings survive save and reload")
{
    test::TempPath dir("obl-start-settings");
    const fs::path pack = MakePack(dir.path, "en", {"en"});
    const auto before = settings::Load(dir.path, pack);
    auto after = before;
    OBL_CHECK(settings::ActivePreset(after) == settings::QualityPreset::Quality);
    settings::ApplyPreset(after, settings::QualityPreset::Performance);
    OBL_CHECK(settings::ActivePreset(after) == settings::QualityPreset::Performance);
    OBL_CHECK(after.hdFonts && !after.sceneFilter);
    settings::Set(after, settings::MenuScale, "200");
    settings::Set(after, settings::HudScale, "125");
    settings::Set(after, settings::HdFonts, "0");
    OBL_CHECK(settings::ActivePreset(after) == settings::QualityPreset::Custom);
    OBL_REQUIRE(settings::Save(dir.path, before, after));
    OBL_CHECK(settings::Load(dir.path, pack) == after);
    settings::ApplyPreset(after, settings::QualityPreset::Balanced);
    OBL_CHECK(settings::ActivePreset(after) == settings::QualityPreset::Balanced);
    OBL_CHECK(after.menuScale == 200 && after.hudScale == 125);
}

OBL_TEST_CASE("start settings: optional FPS display survives save and preset changes")
{
    test::TempPath dir("obl-fps-settings");
    const fs::path pack = MakePack(dir.path, "en", {"en"});
    const auto before = settings::Load(dir.path, pack);
    OBL_CHECK(!before.showFps);
    auto after = before;
    settings::Set(after, settings::ShowFps, "1");
    settings::ApplyPreset(after, settings::QualityPreset::Performance);
    OBL_CHECK(after.showFps);
    OBL_REQUIRE(settings::Save(dir.path, before, after));
    OBL_CHECK(settings::Load(dir.path, pack).showFps);
}
