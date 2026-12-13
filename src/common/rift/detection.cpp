#include "common/rift/detection.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <functional>
namespace riftlift::rift {
namespace {
std::string lower(std::string value) {
  std::ranges::transform(value, value.begin(),
                         [](unsigned char c) { return char(std::tolower(c)); });
  return value;
}
std::string name_of(const fs::path &file) { return lower(paths::utf8(file.filename())); }
// Every regular file below `directory`, skipping hidden folders.
void walk(const fs::path &directory, const std::function<bool(const fs::path &)> &visit) {
  std::error_code ec;
  fs::recursive_directory_iterator it(directory, fs::directory_options::skip_permission_denied, ec), end;
  for (; !ec && it != end; it.increment(ec)) {
    if (it->is_directory(ec)) {
      if (paths::utf8(it->path().filename()).starts_with("."))
        it.disable_recursion_pending();
      continue;
    }
    if (it->is_regular_file(ec) && visit(it->path()))
      return;
  }
}
template <typename T> bool read_at(std::ifstream &in, std::uint64_t offset, T &value) {
  in.seekg(std::streamoff(offset));
  return bool(in.read(reinterpret_cast<char *>(&value), sizeof value));
}
bool contains_any(const fs::path &file, const std::vector<std::string> &needles) {
  size_t overlap = 0;
  for (const auto &n : needles)
    overlap = std::max(overlap, n.size());
  overlap = overlap ? overlap - 1 : 0;
  std::ifstream in(paths::io_path(file), std::ios::binary);
  std::string tail, chunk(1 << 20, '\0');
  while (in) {
    in.read(chunk.data(), std::streamsize(chunk.size()));
    auto got = size_t(in.gcount());
    if (!got)
      break;
    auto payload = lower(tail + chunk.substr(0, got));
    for (const auto &n : needles)
      if (payload.find(n) != std::string::npos)
        return true;
    tail = overlap && payload.size() > overlap ? payload.substr(payload.size() - overlap) : payload;
  }
  return false;
}
const std::set<std::string> &unity_plugins() {
  static const std::set<std::string> names{"oculusxrplugin.dll", "ovrplugin.dll"};
  return names;
}
std::vector<fs::path> unity_executables(const fs::path &directory) {
  std::vector<fs::path> out;
  std::error_code ec;
  for (const auto &entry : fs::directory_iterator(directory, ec)) {
    auto name = paths::utf8(entry.path().filename());
    if (!entry.is_directory(ec) || !name.ends_with("_Data"))
      continue;
    auto exe = directory / paths::from_utf8(name.substr(0, name.size() - 5) + ".exe");
    if (is_pe64(exe))
      out.push_back(exe);
  }
  std::ranges::sort(out);
  return out;
}
// */Binaries/Win64/*-Win64-Shipping.exe one or two folders down.
std::vector<fs::path> unreal_executables(const fs::path &directory) {
  std::vector<fs::path> out;
  std::error_code ec;
  auto search = [&](const fs::path &project) {
    std::error_code inner;
    for (const auto &entry : fs::directory_iterator(project / "Binaries" / "Win64", inner)) {
      auto name = lower(paths::utf8(entry.path().filename()));
      if (name.ends_with("-win64-shipping.exe") && is_pe64(entry.path()))
        out.push_back(entry.path());
    }
  };
  for (const auto &first : fs::directory_iterator(directory, ec)) {
    if (!first.is_directory(ec))
      continue;
    search(first.path());
  }
  for (const auto &first : fs::directory_iterator(directory, ec)) {
    if (!first.is_directory(ec))
      continue;
    std::error_code inner;
    for (const auto &second : fs::directory_iterator(first.path(), inner))
      if (second.is_directory(inner))
        search(second.path());
  }
  std::ranges::sort(out);
  out.erase(std::unique(out.begin(), out.end()), out.end());
  return out;
}
// Section table and data directories of a PE image, for reading by RVA.
class PeImage {
public:
  explicit PeImage(const fs::path &file) : in(paths::io_path(file), std::ios::binary) {
    std::uint32_t pe = 0, signature = 0;
    std::uint16_t sections = 0, optional_size = 0, magic = 0;
    if (!read_at(in, 0x3C, pe) || !read_at(in, pe, signature) || signature != 0x00004550 ||
        !read_at(in, pe + 6, sections) || !read_at(in, pe + 20, optional_size))
      return;
    const std::uint64_t optional = pe + 24;
    if (!read_at(in, optional, magic) || (magic != 0x10B && magic != 0x20B))
      return;
    directories = optional + (magic == 0x20B ? 112 : 96);
    const std::uint64_t first = optional + optional_size;
    for (std::uint16_t i = 0; i < sections && i < 96; ++i) {
      Section s{};
      if (!read_at(in, first + i * 40ull + 8, s))
        return;
      table.push_back(s);
    }
    valid = true;
  }
  explicit operator bool() const { return valid; }
  std::optional<std::uint64_t> file_offset(std::uint32_t rva) const {
    for (const auto &s : table) {
      auto size = std::max(s.virtual_size, s.raw_size);
      if (rva >= s.virtual_address && rva < s.virtual_address + size)
        return std::uint64_t(rva - s.virtual_address) + s.raw_offset;
    }
    return std::nullopt;
  }
  // RVA and size of data directory `index`; nothing when absent.
  std::optional<std::pair<std::uint32_t, std::uint32_t>> directory(unsigned index) {
    std::uint32_t rva = 0, size = 0;
    in.clear();
    if (!read_at(in, directories + index * 8ull, rva) || !read_at(in, directories + index * 8ull + 4, size) || !rva)
      return std::nullopt;
    return std::pair{rva, size};
  }
  template <typename T> bool read(std::uint64_t offset, T &value) {
    in.clear();
    return read_at(in, offset, value);
  }
  std::ifstream &stream() { return in; }

private:
  struct Section {
    std::uint32_t virtual_size, virtual_address, raw_size, raw_offset;
  };
  std::ifstream in;
  std::vector<Section> table;
  std::uint64_t directories = 0;
  bool valid = false;
};
// UTF-16LE text up to its terminator, as UTF-8.
std::string utf8_from_utf16(const std::vector<std::uint16_t> &units) {
  std::string out;
  for (size_t i = 0; i < units.size() && units[i]; ++i) {
    std::uint32_t c = units[i];
    if (c >= 0xD800 && c < 0xDC00 && i + 1 < units.size() && units[i + 1] >= 0xDC00 && units[i + 1] < 0xE000)
      c = 0x10000 + ((c - 0xD800) << 10) + (units[++i] - 0xDC00);
    if (c < 0x80) {
      out += char(c);
    } else if (c < 0x800) {
      out += char(0xC0 | c >> 6), out += char(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      out += char(0xE0 | c >> 12), out += char(0x80 | (c >> 6 & 0x3F)), out += char(0x80 | (c & 0x3F));
    } else {
      out += char(0xF0 | c >> 18), out += char(0x80 | (c >> 12 & 0x3F)), out += char(0x80 | (c >> 6 & 0x3F)),
          out += char(0x80 | (c & 0x3F));
    }
  }
  return out;
}
// An RCDATA resource holding UTF-16 text, in its first language.
std::optional<std::string> rcdata_text(const fs::path &file, std::uint32_t id) {
  PeImage image(file);
  if (!image)
    return std::nullopt;
  auto resources = image.directory(2);
  if (!resources)
    return std::nullopt;
  auto root = image.file_offset(resources->first);
  if (!root)
    return std::nullopt;
  constexpr std::uint32_t subdirectory = 0x80000000u;
  // Offsets inside the resource tree are relative to its root; nullopt = no such entry.
  auto entry = [&](std::uint64_t table, std::optional<std::uint32_t> want) -> std::optional<std::uint32_t> {
    std::uint16_t named = 0, ids = 0;
    if (!image.read(table + 12, named) || !image.read(table + 14, ids))
      return std::nullopt;
    for (unsigned i = 0; i < unsigned(named) + ids && i < 4096; ++i) {
      std::uint32_t name = 0, offset = 0;
      if (!image.read(table + 16 + i * 8ull, name) || !image.read(table + 20 + i * 8ull, offset))
        return std::nullopt;
      if (!want || (!(name & subdirectory) && name == *want))
        return offset;
    }
    return std::nullopt;
  };
  constexpr std::uint32_t rt_rcdata = 10;
  auto type = entry(*root, rt_rcdata);
  if (!type || !(*type & subdirectory))
    return std::nullopt;
  auto named = entry(*root + (*type & ~subdirectory), id);
  if (!named || !(*named & subdirectory))
    return std::nullopt;
  auto language = entry(*root + (*named & ~subdirectory), std::nullopt);
  if (!language || (*language & subdirectory))
    return std::nullopt;
  std::uint32_t rva = 0, size = 0;
  if (!image.read(*root + *language, rva) || !image.read(*root + *language + 4, size) || size > 65536)
    return std::nullopt;
  auto at = image.file_offset(rva);
  if (!at)
    return std::nullopt;
  std::vector<std::uint16_t> units(size / 2);
  auto &in = image.stream();
  in.clear();
  in.seekg(std::streamoff(*at));
  if (!in.read(reinterpret_cast<char *>(units.data()), std::streamsize(units.size() * 2)))
    return std::nullopt;
  return utf8_from_utf16(units);
}
// Windows command-line words: blanks separate, double quotes group.
std::vector<std::string> split_command_line(const std::string &line) {
  std::vector<std::string> out;
  std::string word;
  bool quoted = false, any = false;
  for (char c : line) {
    if (c == '"') {
      quoted = !quoted, any = true;
    } else if (!quoted && (c == ' ' || c == '\t')) {
      if (any)
        out.push_back(std::move(word));
      word.clear(), any = false;
    } else {
      word += c, any = true;
    }
  }
  if (any)
    out.push_back(std::move(word));
  return out;
}
// `relative` (Windows separators allowed) below `root`, each part matched
// without regard to case; nothing when it leaves `root` or does not exist.
std::optional<fs::path> resolve_below(const fs::path &root, std::string relative) {
  std::ranges::replace(relative, '\\', '/');
  fs::path at = root;
  for (const auto &part : paths::from_utf8(relative)) {
    auto name = paths::utf8(part);
    if (name.empty() || name == ".")
      continue;
    if (name == ".." || part.has_root_path() || name.find(':') != std::string::npos)
      return std::nullopt;
    std::error_code ec;
    if (fs::exists(at / part, ec)) {
      at /= part;
      continue;
    }
    std::optional<fs::path> match;
    for (const auto &entry : fs::directory_iterator(at, ec))
      if (name_of(entry.path()) == lower(name)) {
        if (match)
          return std::nullopt;
        match = entry.path();
      }
    if (!match)
      return std::nullopt;
    at = *match;
  }
  return at;
}
} // namespace

bool is_pe64(const fs::path &file) {
  std::ifstream in(paths::io_path(file), std::ios::binary);
  std::array<char, 64> header{};
  if (!in.read(header.data(), header.size()) || header[0] != 'M' || header[1] != 'Z')
    return false;
  std::uint32_t offset;
  std::memcpy(&offset, header.data() + 0x3C, 4);
  std::array<char, 6> signature{};
  in.seekg(offset);
  return in.read(signature.data(), 6) && std::memcmp(signature.data(), "PE\0\0\x64\x86", 6) == 0;
}
std::optional<std::set<std::string>> imported_dlls(const fs::path &file) {
  PeImage image(file);
  if (!image)
    return std::nullopt;
  auto &in = image.stream();
  auto file_offset = [&](std::uint32_t rva) { return image.file_offset(rva); };
  auto read_name = [&](std::uint32_t rva) -> std::string {
    auto at = file_offset(rva);
    if (!at)
      return {};
    in.clear();
    in.seekg(std::streamoff(*at));
    std::string name;
    for (char c; name.size() < 260 && in.get(c) && c;)
      name += c;
    return lower(name);
  };
  std::set<std::string> out;
  // Import descriptors are 20 bytes with the name RVA at +12; delay-load
  // descriptors are 32 bytes with the name RVA at +4.
  for (auto [index, stride, name_at] : {std::array<unsigned, 3>{1, 20, 12}, std::array<unsigned, 3>{13, 32, 4}}) {
    auto table = image.directory(index);
    if (!table)
      continue;
    auto at = file_offset(table->first);
    if (!at)
      continue;
    for (unsigned i = 0; i < 4096; ++i) {
      std::array<std::uint32_t, 8> row{};
      in.clear();
      if (!read_at(in, *at + std::uint64_t(i) * stride, row))
        break;
      if (std::ranges::all_of(std::span(row).first(stride / 4), [](auto v) { return v == 0; }))
        break;
      auto name = read_name(row[name_at / 4]);
      if (!name.empty())
        out.insert(name);
    }
  }
  return out;
}
bool uses_oculus_runtime(const fs::path &directory) {
  std::vector<fs::path> executables;
  bool found = false;
  walk(directory, [&](const fs::path &file) {
    auto name = name_of(file);
    if (name.ends_with(".exe") && is_pe64(file))
      executables.push_back(file);
    if (name != "libovrrt64_1.dll" && !unity_plugins().contains(name))
      return false;
    bool x64_folder = false;
    for (const auto &part : file)
      x64_folder |= lower(paths::utf8(part)) == "win64" || lower(paths::utf8(part)) == "x86_64";
    found = name == "libovrrt64_1.dll" || x64_folder || is_pe64(file);
    return found;
  });
  if (found)
    return true;
  return std::ranges::any_of(executables, [](auto &exe) { return contains_any(exe, {"libovrrt64_1.dll"}); });
}
bool uses_openvr_runtime(const fs::path &directory) {
  bool found = false;
  walk(directory, [&](const fs::path &file) { return found = name_of(file) == "openvr_api.dll"; });
  return found;
}
bool uses_unity_oculus_plugin(const fs::path &directory) {
  bool found = false;
  walk(directory, [&](const fs::path &file) { return found = unity_plugins().contains(name_of(file)); });
  return found;
}
bool uses_d3d12_runtime(const fs::path &executable) {
  if (auto imported = imported_dlls(executable); imported && !imported->empty()) {
    if (imported->contains("d3d12.dll") && !imported->contains("d3d11.dll"))
      return true;
    // Multi-renderer engines import both and default to D3D11 unless asked;
    // a real D3D11 import outweighs an unused D3D12 renderer.
    if (imported->contains("d3d11.dll"))
      return false;
  }
  static const std::string wide{"d\0003\000d\0001\0002\000.\000d\000l\000l\000", 18};
  return contains_any(executable, {"d3d12.dll", wide});
}
bool is_unreal_shipping(const fs::path &executable) {
  std::vector<std::string> parts;
  for (const auto &part : executable)
    parts.push_back(lower(paths::utf8(part)));
  return name_of(executable).ends_with("-win64-shipping.exe") && parts.size() >= 3 &&
         parts[parts.size() - 3] == "binaries" && parts[parts.size() - 2] == "win64";
}
bool is_unity_player(const fs::path &executable) {
  std::error_code ec;
  return fs::is_directory(executable.parent_path() / paths::from_utf8(paths::utf8(executable.stem()) + "_Data"), ec);
}
std::optional<BootstrapTarget> unreal_bootstrap_target(const fs::path &executable) {
  const auto name = name_of(executable);
  if (!name.ends_with(".exe") || name.ends_with("-win64-shipping.exe") || name.ends_with("-win64-test.exe"))
    return std::nullopt;
  const auto root = executable.parent_path();
  // UE's bootstrapper (BootstrapPackagedGame) carries the game binary and
  // its arguments as RCDATA 201 and 202, relative to its own folder; content-
  // only projects start Engine/…/UE4Game-*.exe with the .uproject this way.
  if (auto file = rcdata_text(executable, 201); file && !file->empty())
    if (auto target = resolve_below(root, *file); target && is_pe64(*target) && *target != executable)
      return BootstrapTarget{*target, split_command_line(rcdata_text(executable, 202).value_or(""))};
  // Without those resources the binary is looked up by name.
  auto stem = paths::utf8(executable.stem());
  auto shipping = root / paths::from_utf8(stem) / "Binaries" / "Win64" / paths::from_utf8(stem + "-Win64-Shipping.exe");
  if (is_pe64(shipping))
    return BootstrapTarget{shipping, {}};
  // The project folder and binary need not repeat the bootstrapper's name
  // ("Aircar.exe" starts "Aircar/…/AirCar-Win64-Shipping.exe", "DamagedCore.exe"
  // starts "Sandman/…"). A bootstrapper sits beside the engine's own folder;
  // its game is then the one shipping binary of a project folder next to it.
  // Engine/…/UE4Game-*.exe is skipped here: it needs the project passed in.
  std::error_code ec;
  if (!fs::is_directory(root / "Engine", ec))
    return std::nullopt;
  std::vector<fs::path> found;
  for (const auto &project : fs::directory_iterator(root, ec)) {
    if (!project.is_directory(ec) || name_of(project.path()) == "engine")
      continue;
    std::error_code inner;
    for (const auto &entry : fs::directory_iterator(project.path() / "Binaries" / "Win64", inner))
      if (name_of(entry.path()).ends_with("-win64-shipping.exe") && is_pe64(entry.path()))
        found.push_back(entry.path());
  }
  if (found.size() == 1)
    return BootstrapTarget{found.front(), {}};
  // Several projects: only a name match is certain, so ambiguity keeps the bootstrapper.
  const auto want = lower(stem) + "-win64-shipping.exe";
  std::optional<BootstrapTarget> match;
  for (const auto &exe : found)
    if (name_of(exe) == want) {
      if (match)
        return std::nullopt;
      match = BootstrapTarget{exe, {}};
    }
  return match;
}
fs::path best_windows_executable(const fs::path &root, const fs::path &preferred) {
  std::error_code ec;
  auto directory = fs::weakly_canonical(root, ec);
  if (ec)
    directory = root;
  auto chosen = preferred.empty() ? fs::path{} : fs::weakly_canonical(directory / preferred, ec);
  if (auto unreal = unreal_executables(directory); !unreal.empty()) {
    if (!chosen.empty()) {
      auto stem = lower(paths::utf8(chosen.stem()));
      for (const auto &exe : unreal)
        if (name_of(exe).starts_with(stem))
          return exe;
    }
    return unreal.front();
  }
  auto unity = unity_executables(directory);
  if (!chosen.empty() && std::ranges::find(unity, chosen) != unity.end())
    return chosen;
  if (!unity.empty())
    return unity.front();
  if (!chosen.empty() && is_pe64(chosen))
    return chosen;
  static const std::array<std::string_view, 9> not_games{
      "crash", "helper", "installer", "prereq", "redist", "report", "setup", "unins", "uninstall"};
  std::vector<fs::path> candidates;
  walk(directory, [&](const fs::path &file) {
    auto name = name_of(file);
    if (name.ends_with(".exe") && is_pe64(file) &&
        std::ranges::none_of(not_games, [&](auto marker) { return name.find(marker) != std::string::npos; }))
      candidates.push_back(file);
    return false;
  });
  if (candidates.empty())
    throw std::runtime_error("No 64-bit game executable was found (preferred: " +
                             (preferred.empty() ? std::string("<auto-detect>") : paths::utf8(preferred)) + ").");
  auto depth = [&](const fs::path &p) { return std::distance(p.lexically_relative(directory).begin(),
                                                             p.lexically_relative(directory).end()); };
  std::ranges::sort(candidates, [&](const fs::path &a, const fs::path &b) {
    auto da = depth(a), db = depth(b);
    return da != db ? da < db : a < b;
  });
  return candidates.front();
}
} // namespace riftlift::rift
