#pragma once
// What a Windows game install is, read from its files: which executable is
// the real game process and which VR APIs and engine it uses. The runtime
// picks its translation path from these; no title list is kept.
#include "common/paths.h"
#include <optional>
#include <set>
#include <string>
#include <vector>
namespace riftlift::rift {
bool is_pe64(const fs::path &file);
// Lower-case DLL names from the normal and delay-load import tables, or
// nothing when the file is not a readable PE image.
std::optional<std::set<std::string>> imported_dlls(const fs::path &file);
bool uses_oculus_runtime(const fs::path &directory);
bool uses_openvr_runtime(const fs::path &directory);
// OculusXRPlugin.dll or OVRPlugin.dll: Unity's native Oculus integrations.
bool uses_unity_oculus_plugin(const fs::path &directory);
bool uses_d3d12_runtime(const fs::path &executable);
bool is_unreal_shipping(const fs::path &executable);
bool is_unity_player(const fs::path &executable);
// The game binary an Unreal bootstrapper starts, if `executable` is one: the
// child would run without the runtime, so launches target it directly. The
// bootstrapper's embedded target and arguments are used when present (also
// Engine/…/UE4Game-*.exe with the project); otherwise names are matched
// without regard to case, and a project folder named differently is found
// when it is the only one beside the Engine folder.
struct BootstrapTarget {
  fs::path executable;
  std::vector<std::string> arguments; // to put before the game's own
};
std::optional<BootstrapTarget> unreal_bootstrap_target(const fs::path &executable);
// The actual 64-bit game process, avoiding engine bootstrappers, crash
// reporters and installers. `preferred` is relative to `directory`.
fs::path best_windows_executable(const fs::path &directory, const fs::path &preferred = {});
} // namespace riftlift::rift
