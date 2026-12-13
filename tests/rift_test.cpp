#include "common/rift/game.h"
#include "common/rift/local_games.h"
#include "common/rift/detection.h"
#include <cstring>
#include "tests/temp_dir.h"
#include <doctest/doctest.h>

using namespace riftlift;
using riftlift::test::TempDir;

namespace {
rift::Game sample(const fs::path &directory) {
  rift::Game g;
  g.slug = "lone-echo";
  g.name = "Lone Echo";
  g.app_id = "1368187813209608";
  g.app_key = "ready-at-dawn-echo-arena";
  g.directory = directory;
  g.executable = "bin/win7/loneecho.exe";
  g.arguments = {"-vr"};
  return g;
}
} // namespace

TEST_CASE("slugs") {
  CHECK(rift::slugify("Lone Echo: Deluxe") == "lone-echo-deluxe");
  CHECK(rift::slugify("FIVE NIGHTS AT FREDDY'S: HELP WANTED") == "five-nights-at-freddy-s-help-wanted");
  CHECK(rift::slugify("!!!") == "meta-rift-game");
  CHECK(rift::valid_slug("superhot-vr"));
  CHECK_FALSE(rift::valid_slug("Superhot"));
  CHECK_FALSE(rift::valid_slug("-a"));
  CHECK_FALSE(rift::valid_slug("../x"));
  CHECK_FALSE(rift::valid_slug(""));
}

TEST_CASE("launch arguments keep Windows paths and round-trip") {
  CHECK(rift::split_arguments(R"(-log C:\Logs\run.txt -config "C:\Program Files\Game\vr.ini" \\server\share)") ==
        std::vector<std::string>{"-log", R"(C:\Logs\run.txt)", "-config", R"(C:\Program Files\Game\vr.ini)",
                                 R"(\\server\share)"});
  for (const auto &arguments : std::vector<std::vector<std::string>>{
           {"-level", "gpr_020_post_tutorial"},
           {"C:\\Folder With Space\\", "Z:\\data\\"},
           {"", "it's", "say \"hi\"", "both ' and \""}})
    CHECK(rift::split_arguments(rift::join_arguments(arguments)) == arguments);
  CHECK_THROWS(rift::split_arguments("\"unclosed"));
}

TEST_CASE("DLL overrides") {
  CHECK_NOTHROW(rift::validate_dll_overrides(""));
  CHECK_NOTHROW(rift::validate_dll_overrides("version=n,b;winhttp=n,b"));
  CHECK_NOTHROW(rift::validate_dll_overrides("d3d11,dxgi=n; *xinput1_3=b"));
  CHECK_NOTHROW(rift::validate_dll_overrides("mscoree="));
  CHECK_THROWS(rift::validate_dll_overrides("version=oops"));
  CHECK_THROWS(rift::validate_dll_overrides("version"));
  CHECK_THROWS(rift::validate_dll_overrides("bad name=n"));
}

TEST_CASE("game records round-trip and keep unknown fields") {
  TempDir dir("record");
  auto game = sample(dir.path);
  game.launch_options = {"-screen-fullscreen", "0"};
  game.environment = {{"PROTON_LOG", "1"}};
  game.dll_overrides = "version=n,b";
  auto json = game.json();
  json["future_field"] = {{"kept", true}};
  auto parsed = rift::Game::parse(json);
  CHECK(parsed.json() == json);
  CHECK(parsed.launch_options == game.launch_options);

  SUBCASE("saved and loaded from the data folder") {
    TempDir data("data");
    rift::save(data.path, parsed);
    auto loaded = rift::load(data.path, "lone-echo");
    CHECK(loaded.json() == json);
    auto all = rift::load_all(data.path);
    CHECK(all.complete);
    REQUIRE(all.games.size() == 1);
    rift::remove_record(data.path, "lone-echo");
    CHECK(rift::load_all(data.path).games.empty());
  }
  SUBCASE("old records") {
    auto old = json;
    old.erase("source");
    old.erase("launch_options");
    old.erase("dll_overrides");
    old.erase("environment");
    auto loaded = rift::Game::parse(old);
    CHECK(loaded.source == "meta");
    CHECK(loaded.launch_options.empty());
    CHECK(loaded.environment.empty());
    old["app_key"] = "steam.app.617830";
    CHECK(rift::Game::parse(old).source == "steam");
  }
  SUBCASE("invalid fields") {
    auto bad = json;
    bad["executable"] = "../outside.exe";
    CHECK_THROWS(rift::Game::parse(bad));
    bad = json;
    bad["environment"] = {{"export PROTON_LOG", "1"}};
    CHECK_THROWS(rift::Game::parse(bad));
    bad = json;
    bad["dll_overrides"] = "version=oops";
    CHECK_THROWS(rift::Game::parse(bad));
  }
}

TEST_CASE("a record that cannot be read leaves the scan incomplete") {
  TempDir data("data");
  rift::save(data.path, sample(data.path));
  test::write(rift::state_dir(data.path) / "games" / "broken.json", "{");
  auto all = rift::load_all(data.path);
  CHECK_FALSE(all.complete);
  CHECK(all.games.size() == 1);
}

TEST_CASE("local games") {
  TempDir root("local");
  SUBCASE("UE4's bin/win10 layout uses the project folder") {
    test::write(root / "MyGame/bin/win10/MyGame.exe", "MZ");
    auto g = rift::local_game(root / "MyGame/bin/win10/MyGame.exe", "My Game");
    CHECK(g.slug == "my-game");
    CHECK(g.source == "local");
    CHECK(g.directory == fs::weakly_canonical(root / "MyGame"));
    CHECK(g.executable == "bin/win10/MyGame.exe");
    CHECK(g.app_key == "MyGame");
  }
  SUBCASE("a plain folder") {
    test::write(root / "Game/Game.exe", "MZ");
    auto g = rift::local_game(root / "Game/Game.exe", {}, {}, "-vr \"two words\"");
    CHECK(g.name == "Game");
    CHECK(g.app_key == "local.game");
    CHECK(g.arguments == std::vector<std::string>{"-vr", "two words"});
  }
  SUBCASE("only Windows executables") {
    test::write(root / "Game/run.sh", "#!/bin/sh");
    CHECK_THROWS(rift::local_game(root / "Game/run.sh"));
    CHECK_THROWS(rift::local_game(root / "Game/missing.exe"));
  }
  SUBCASE("adding keeps settings and avoids taken slugs") {
    TempDir data("data");
    test::write(root / "Game/Game.exe", "MZ");
    test::write(root / "Other/Game.exe", "MZ");
    auto first = rift::add_game(data.path, rift::local_game(root / "Game/Game.exe"));
    first.launch_options = {"-x"};
    rift::save(data.path, first);
    auto again = rift::add_game(data.path, rift::local_game(root / "Game/Game.exe"));
    CHECK(again.slug == "game");
    CHECK(again.launch_options == std::vector<std::string>{"-x"});
    auto other = rift::add_game(data.path, rift::local_game(root / "Other/Game.exe"));
    CHECK(other.slug == "game-local");
    auto third = rift::add_game(data.path, [&] {
      test::write(root / "Third/Game.exe", "MZ");
      return rift::local_game(root / "Third/Game.exe");
    }());
    CHECK(third.slug == "game-local-2");
  }
}

TEST_CASE("Steam's text KeyValues") {
  auto parsed = rift::parse_text_vdf("// heading\n\"users\" { \"123\" { \"Name\" \"A \\\"quoted\\\" name\" "
                                     "\"Path\" \"C:\\Games\" \"Escaped\" \"C:\\\\Program Files\" } }");
  CHECK(parsed == Json{{"users", {{"123", {{"Name", "A \"quoted\" name"}, {"Path", "C:\\Games"},
                                            {"Escaped", "C:\\Program Files"}}}}}});
  CHECK_THROWS(rift::parse_text_vdf("\"a\" { \"b\" \"c\""));
  CHECK_THROWS(rift::parse_text_vdf("}"));
}

TEST_CASE("Steam library folders") {
  TempDir steam("steam");
  TempDir other("library");
  fs::create_directories(other / "steamapps");
  test::write(steam / "steamapps/libraryfolders.vdf",
              "\"libraryfolders\" { \"0\" { \"path\" \"" + paths::utf8(steam.path) + "\" } \"1\" { \"path\" \"" +
                  paths::utf8(other.path) + "\" } }");
  auto roots = rift::steam_library_roots(steam.path);
  REQUIRE(roots.size() == 2);
  CHECK(roots[1] == fs::weakly_canonical(other.path));
  // A game without the Oculus runtime is not listed.
  test::write(steam / "steamapps/appmanifest_10.acf",
              "\"AppState\" { \"appid\" \"10\" \"name\" \"Flat Game\" \"installdir\" \"Flat\" }");
  test::write(steam / "steamapps/common/Flat/Flat.exe", "MZ");
  CHECK(rift::steam_oculus_games(steam.path).empty());
}

namespace {
// The smallest file is_pe64 accepts: MZ, e_lfanew = 64, then an x64 PE signature.
std::string pe64() {
  std::string bytes(64, '\0');
  bytes[0] = 'M', bytes[1] = 'Z', bytes[0x3C] = 64;
  return bytes + std::string("PE\0\0\x64\x86", 6);
}
// A PE32+ image whose one section holds RCDATA resources: id → UTF-16 text,
// laid out like UE's BootstrapPackagedGame (201 = binary, 202 = arguments).
std::string pe64_with_rcdata(const std::vector<std::pair<std::uint32_t, std::u16string>> &items,
                             std::uint32_t resource_rva = 0x1000) {
  std::string out(0x200, '\0');
  auto put16 = [](std::string &b, size_t at, std::uint16_t v) { std::memcpy(b.data() + at, &v, 2); };
  auto put32 = [](std::string &b, size_t at, std::uint32_t v) { std::memcpy(b.data() + at, &v, 4); };
  out[0] = 'M', out[1] = 'Z', out[0x3C] = 64;
  std::memcpy(out.data() + 64, "PE\0\0\x64\x86", 6);
  put16(out, 64 + 6, 1);         // sections
  put16(out, 64 + 20, 240);      // optional header size
  const size_t optional = 64 + 24, section = optional + 240;
  put16(out, optional, 0x20B);
  // resources: root (1 type) → type dir (n ids) → n name dirs (1 language) → n data entries → texts
  const size_t n = items.size(), type_dir = 24, names = type_dir + 16 + 8 * n, data = names + 24 * n;
  std::string rsrc(data + 16 * n, '\0');
  put16(rsrc, 14, 1), put32(rsrc, 16, 10), put32(rsrc, 20, 0x80000000u | type_dir);
  put16(rsrc, type_dir + 14, std::uint16_t(n));
  for (size_t i = 0; i < n; ++i) {
    put32(rsrc, type_dir + 16 + 8 * i, items[i].first);
    put32(rsrc, type_dir + 20 + 8 * i, 0x80000000u | std::uint32_t(names + 24 * i));
    put16(rsrc, names + 24 * i + 14, 1);
    put32(rsrc, names + 24 * i + 16, 1033), put32(rsrc, names + 24 * i + 20, std::uint32_t(data + 16 * i));
  }
  for (size_t i = 0; i < n; ++i) {
    put32(rsrc, data + 16 * i, std::uint32_t(0x1000 + rsrc.size()));
    auto text = items[i].second + u'\0';
    put32(rsrc, data + 16 * i + 4, std::uint32_t(text.size() * 2));
    rsrc.append(reinterpret_cast<const char *>(text.data()), text.size() * 2);
  }
  put32(out, optional + 112 + 16, resource_rva), put32(out, optional + 112 + 20, std::uint32_t(rsrc.size()));
  std::memcpy(out.data() + section, ".rsrc", 5);
  put32(out, section + 8, std::uint32_t(rsrc.size())), put32(out, section + 12, 0x1000);
  put32(out, section + 16, std::uint32_t(rsrc.size())), put32(out, section + 20, 0x200);
  return out + rsrc;
}
std::optional<fs::path> target_of(const fs::path &bootstrapper) {
  auto target = rift::unreal_bootstrap_target(bootstrapper);
  return target ? std::optional{target->executable} : std::nullopt;
}
} // namespace

TEST_CASE("an Unreal bootstrapper leads to its shipping binary") {
  TempDir dir("bootstrap");
  auto root = dir.path;
  SUBCASE("same name") {
    test::write(root / "ADR1FT/Binaries/Win64/ADR1FT-Win64-Shipping.exe", pe64());
    CHECK(target_of(root / "ADR1FT.exe") ==
          root / "ADR1FT/Binaries/Win64/ADR1FT-Win64-Shipping.exe");
  }
  SUBCASE("other case (Aircar.exe → AirCar-Win64-Shipping.exe)") {
    fs::create_directories(root / "Engine/Binaries");
    test::write(root / "Aircar/Binaries/Win64/AirCar-Win64-Shipping.exe", pe64());
    CHECK(target_of(root / "Aircar.exe") ==
          root / "Aircar/Binaries/Win64/AirCar-Win64-Shipping.exe");
  }
  SUBCASE("other project name, the only project beside Engine") {
    fs::create_directories(root / "Engine/Binaries");
    test::write(root / "Sandman/Binaries/Win64/Sandman-Win64-Shipping.exe", pe64());
    test::write(root / "Sandman/Content/x.pak", "");
    CHECK(target_of(root / "DamagedCore.exe") ==
          root / "Sandman/Binaries/Win64/Sandman-Win64-Shipping.exe");
  }
  SUBCASE("without an Engine folder nothing is guessed") {
    test::write(root / "Sandman/Binaries/Win64/Sandman-Win64-Shipping.exe", pe64());
    CHECK_FALSE(target_of(root / "DamagedCore.exe"));
  }
  SUBCASE("Engine's own UE4Game needs the project and is not taken") {
    test::write(root / "Engine/Binaries/Win64/UE4Game-Win64-Shipping.exe", pe64());
    CHECK_FALSE(target_of(root / "ShowdownDemo.exe"));
  }
  SUBCASE("two projects: the name decides, otherwise nothing") {
    fs::create_directories(root / "Engine/Binaries");
    test::write(root / "A/Binaries/Win64/Game-Win64-Shipping.exe", pe64());
    test::write(root / "B/Binaries/Win64/Tool-Win64-Shipping.exe", pe64());
    CHECK(target_of(root / "game.exe") == root / "A/Binaries/Win64/Game-Win64-Shipping.exe");
    CHECK_FALSE(target_of(root / "Other.exe"));
  }
  SUBCASE("a stub that is not PE64, or a shipping binary itself, is left alone") {
    fs::create_directories(root / "Engine/Binaries");
    test::write(root / "Game/Binaries/Win64/Game-Win64-Shipping.exe", "MZ");
    CHECK_FALSE(target_of(root / "Game.exe"));
    test::write(root / "Game/Binaries/Win64/Game-Win64-Shipping.exe", pe64());
    CHECK_FALSE(target_of(root / "Game/Binaries/Win64/Game-Win64-Shipping.exe"));
    CHECK_FALSE(target_of(root / "Game.bat"));
  }
  SUBCASE("a missing folder is no error") {
    CHECK_FALSE(target_of(root / "gone/Game.exe"));
  }
}

TEST_CASE("an Unreal bootstrapper's embedded target and arguments are used") {
  TempDir dir("bootstrap-rcdata");
  auto root = dir.path;
  const auto ue4game = root / "Engine/Binaries/Win64/UE4Game-Win64-Shipping.exe";
  SUBCASE("UE4Game with the project (Showdown, VR Funhouse)") {
    test::write(ue4game, pe64());
    test::write(root / "ShowdownDemo.exe",
                pe64_with_rcdata({{201, u"Engine\\Binaries\\Win64\\UE4Game-Win64-Shipping.exe"},
                                  {202, u"..\\..\\..\\ShowdownDemo\\ShowdownDemo.uproject"}}));
    auto target = rift::unreal_bootstrap_target(root / "ShowdownDemo.exe");
    REQUIRE(target);
    CHECK(target->executable == ue4game);
    CHECK(target->arguments == std::vector<std::string>{"..\\..\\..\\ShowdownDemo\\ShowdownDemo.uproject"});
  }
  SUBCASE("a Test build, other case on disk, forward slashes, quoted words") {
    test::write(root / "Engine/Binaries/Win64/UE4Game-Win64-Test.exe", pe64());
    test::write(root / "showup.exe", pe64_with_rcdata({{201, u"engine/binaries/win64/ue4game-win64-test.exe"},
                                                       {202, u"\"My Game\\x.uproject\"  -log \"\""}}));
    auto target = rift::unreal_bootstrap_target(root / "showup.exe");
    REQUIRE(target);
    CHECK(target->executable == root / "Engine/Binaries/Win64/UE4Game-Win64-Test.exe");
    CHECK(target->arguments == std::vector<std::string>{"My Game\\x.uproject", "-log", ""});
  }
  SUBCASE("a target with non-ASCII names") {
    const auto game = root / paths::from_utf8("Jeu été/Binaries/Win64/Jeu-Win64-Shipping.exe");
    test::write(game, pe64());
    test::write(root / "Jeu.exe", pe64_with_rcdata({{201, u"Jeu \u00e9t\u00e9\\Binaries\\Win64\\Jeu-Win64-Shipping.exe"},
                                                    {202, u"\u00e9t\u00e9"}}));
    auto target = rift::unreal_bootstrap_target(root / "Jeu.exe");
    REQUIRE(target);
    CHECK(target->executable == game);
    CHECK(target->arguments == std::vector<std::string>{"\u00e9t\u00e9"});
  }
  SUBCASE("only the binary, no arguments") {
    test::write(root / "AirCar/Binaries/Win64/AirCar-Win64-Shipping.exe", pe64());
    test::write(root / "Aircar.exe", pe64_with_rcdata({{201, u"AirCar/Binaries/Win64/AirCar-Win64-Shipping.exe"}}));
    auto target = rift::unreal_bootstrap_target(root / "Aircar.exe");
    REQUIRE(target);
    CHECK(target->arguments.empty());
  }
  SUBCASE("a target leaving the folder, absolute or missing falls back to the names") {
    test::write(dir.path.parent_path() / "outside.exe", pe64());
    for (auto bad : {u"..\\outside.exe", u"/bin/sh", u"C:\\Windows\\x.exe", u"Engine\\nothing.exe", u""}) {
      test::write(root / "Game.exe", pe64_with_rcdata({{201, bad}, {202, u"x"}}));
      CHECK_FALSE(target_of(root / "Game.exe"));
      test::write(root / "Game/Binaries/Win64/Game-Win64-Shipping.exe", pe64());
      auto target = rift::unreal_bootstrap_target(root / "Game.exe");
      REQUIRE(target);
      CHECK(target->executable == root / "Game/Binaries/Win64/Game-Win64-Shipping.exe");
      CHECK(target->arguments.empty());
      fs::remove_all(root / "Game");
    }
    fs::remove(dir.path.parent_path() / "outside.exe");
  }
  SUBCASE("a target that is the bootstrapper itself, or no PE64, is ignored") {
    test::write(root / "Self.exe", pe64_with_rcdata({{201, u"Self.exe"}}));
    CHECK_FALSE(target_of(root / "Self.exe"));
    test::write(root / "Engine/Binaries/Win64/Stub.exe", "MZ");
    test::write(root / "Stub.exe", pe64_with_rcdata({{201, u"Engine\\Binaries\\Win64\\Stub.exe"}}));
    CHECK_FALSE(target_of(root / "Stub.exe"));
  }
  SUBCASE("a broken resource table is no error") {
    test::write(ue4game, pe64());
    test::write(root / "Broken.exe", pe64_with_rcdata({{201, u"Engine\\Binaries\\Win64\\UE4Game-Win64-Shipping.exe"}},
                                                      0x9000));   // points outside every section
    CHECK_FALSE(target_of(root / "Broken.exe"));
    auto cut = pe64_with_rcdata({{201, u"Engine\\Binaries\\Win64\\UE4Game-Win64-Shipping.exe"}});
    test::write(root / "Cut.exe", cut.substr(0, 0x220));   // ends inside the tree
    CHECK_FALSE(target_of(root / "Cut.exe"));
    CHECK(rift::imported_dlls(root / "Cut.exe"));         // the shared PE reader still reads headers
  }
}
