// Companion CLI for sfm-native-loader (mirrors SheepyLord/Gmod-Workshop-RTX-Remix loader/cli/nlctl.cpp).
// Manages installing/uninstalling the 32-bit proxy in SourceFilmmaker\game,
// inspecting status, listing/switching packages, and creating/verifying SHA-256 manifests.
#include "core/config.h"
#include "core/fs_util.h"
#include "core/manifest.h"
#include "core/sha256.h"
#include <windows.h>
#include <filesystem>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using snl::fs_util::utf8_to_wide;
using snl::fs_util::wide_to_utf8;

namespace {

fs::path exe_dir() {
  wchar_t buf[32768]{};
  GetModuleFileNameW(nullptr, buf, 32768);
  return fs::path(buf).parent_path();
}

void print_usage() {
  std::cout
      << "sfm-nlctl - Source Filmmaker Native Loader CLI (v0.1.0, x86)\n\n"
      << "Usage:\n"
      << "  sfm-nlctl status <sfm_game_dir>\n"
      << "  sfm-nlctl install <sfm_game_dir>\n"
      << "  sfm-nlctl uninstall <sfm_game_dir>\n"
      << "  sfm-nlctl list <sfm_game_dir>\n"
      << "  sfm-nlctl use <sfm_game_dir> <package_rel_path> [d3d9-preload|shaderapi-preload]\n"
      << "  sfm-nlctl off <sfm_game_dir>\n"
      << "  sfm-nlctl on <sfm_game_dir>\n"
      << "  sfm-nlctl pack <package_dir> <id> <version> <backend> <entry_dll> [runtime_subdir]\n"
      << "  sfm-nlctl verify <package_dir>\n";
}

int cmd_status(const fs::path& game_dir) {
  const auto bin = game_dir / L"bin";
  const auto cfg_path = game_dir / L"native-loader" / L"config.json";
  std::cout << "SFM game dir: " << wide_to_utf8(game_dir.wstring()) << "\n";
  std::cout << "  sfm.exe:               " << (fs::exists(game_dir / L"sfm.exe") ? "present" : "missing") << "\n";
  std::cout << "  bin\\wsock32.dll:       " << (fs::exists(bin / L"wsock32.dll") ? "installed" : "not installed") << "\n";
  std::cout << "  bin\\sfm_native_loader: " << (fs::exists(bin / L"sfm_native_loader.dll") ? "installed" : "not installed") << "\n";
  std::cout << "  bin\\d3d9.dll:          " << (fs::exists(bin / L"d3d9.dll") ? "present (preserved!)" : "absent") << "\n";
  std::cout << "  bin\\d3d9_vlk.dll:      " << (fs::exists(bin / L"d3d9_vlk.dll") ? "present (preserved!)" : "absent") << "\n";
  std::cout << "  bin\\shaderapidx9.dll:  " << (fs::exists(bin / L"shaderapidx9.dll") ? "present" : "missing") << "\n";

  auto cr = snl::config::load_from_file(cfg_path);
  if (!cr.ok) {
    std::cout << "  config.json:           ERROR: " << cr.error << "\n";
    return 1;
  }
  if (!cr.config.from_file) {
    std::cout << "  config.json:           not present (defaults)\n";
  } else {
    std::cout << "  config.json:\n";
    std::cout << "    enabled:        " << (cr.config.enabled ? "true" : "false") << "\n";
    std::cout << "    rtx_enabled:    " << (cr.config.rtx_enabled ? "true" : "false") << "\n";
    std::cout << "    backend:        " << snl::config::backend_name(cr.config.backend) << "\n";
    std::cout << "    active_package: " << (cr.config.active_package.empty() ? "(none)" : cr.config.active_package) << "\n";
    std::cout << "    runtime_dir:    " << (cr.config.runtime_dir.empty() ? "(from package)" : cr.config.runtime_dir) << "\n";
    std::cout << "    runtime_dll:    " << cr.config.runtime_dll << "\n";
  }
  return 0;
}

int cmd_install(const fs::path& game_dir) {
  const auto src_bin = exe_dir() / L"game" / L"bin";
  const auto dst_bin = game_dir / L"bin";
  const auto src_cfg = exe_dir() / L"game" / L"native-loader" / L"config.json";
  const auto dst_cfg = game_dir / L"native-loader" / L"config.json";

  if (!fs::is_directory(dst_bin)) {
    std::cerr << "Error: " << wide_to_utf8(dst_bin.wstring()) << " does not exist.\n";
    return 1;
  }
  std::error_code ec;
  fs::create_directories(game_dir / L"native-loader" / L"packages", ec);
  for (const wchar_t* name : {L"wsock32.dll", L"sfm_native_loader.dll"}) {
    if (!fs::is_regular_file(src_bin / name)) {
      std::cerr << "Error: missing built binary " << wide_to_utf8((src_bin / name).wstring()) << "\n";
      return 1;
    }
    fs::copy_file(src_bin / name, dst_bin / name, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      std::cerr << "Error copying " << wide_to_utf8(name) << ": " << ec.message() << "\n";
      return 1;
    }
    std::cout << "Installed " << wide_to_utf8((dst_bin / name).wstring()) << "\n";
  }
  if (!fs::exists(dst_cfg)) {
    if (fs::exists(src_cfg)) {
      fs::copy_file(src_cfg, dst_cfg, fs::copy_options::none, ec);
    } else {
      snl::config::Config def;
      std::string err;
      snl::config::save_to_file(dst_cfg, def, &err);
    }
    std::cout << "Created default " << wide_to_utf8(dst_cfg.wstring()) << "\n";
  } else {
    std::cout << "Kept existing " << wide_to_utf8(dst_cfg.wstring()) << "\n";
  }
  return 0;
}

int cmd_uninstall(const fs::path& game_dir) {
  const auto dst_bin = game_dir / L"bin";
  std::error_code ec;
  for (const wchar_t* name : {L"wsock32.dll", L"sfm_native_loader.dll"}) {
    const auto p = dst_bin / name;
    if (fs::exists(p)) {
      fs::remove(p, ec);
      if (ec) {
        std::cerr << "Error removing " << wide_to_utf8(p.wstring()) << ": " << ec.message() << "\n";
        return 1;
      }
      std::cout << "Removed " << wide_to_utf8(p.wstring()) << "\n";
    }
  }
  std::cout << "Kept native-loader\\config.json and packages\\. Remove manually if desired.\n";
  return 0;
}

int cmd_list(const fs::path& game_dir) {
  const auto pkgs = game_dir / L"native-loader" / L"packages";
  if (!fs::is_directory(pkgs)) {
    std::cout << "(no packages directory)\n";
    return 0;
  }
  int count = 0;
  for (const auto& entry : fs::recursive_directory_iterator(pkgs)) {
    if (entry.is_regular_file() && entry.path().filename() == L"manifest.json") {
      const auto rel = fs::relative(entry.path().parent_path(), pkgs);
      auto ml = snl::manifest::load_from_file(entry.path());
      if (ml.ok) {
        std::cout << "  " << wide_to_utf8(rel.generic_wstring())
                  << "  [" << ml.manifest.backend << ", " << ml.manifest.entry_dll
                  << ", " << ml.manifest.files.size() << " files]\n";
      } else {
        std::cout << "  " << wide_to_utf8(rel.generic_wstring()) << "  [INVALID: " << ml.error << "]\n";
      }
      ++count;
    }
  }
  if (count == 0) std::cout << "(no packages with manifest.json found)\n";
  return 0;
}

int cmd_use(const fs::path& game_dir, const std::string& pkg_rel, const std::string& backend_opt) {
  const auto cfg_path = game_dir / L"native-loader" / L"config.json";
  auto cr = snl::config::load_from_file(cfg_path);
  if (!cr.ok) {
    std::cerr << "Error reading config.json: " << cr.error << "\n";
    return 1;
  }
  auto cfg = cr.config;
  cfg.active_package = pkg_rel;
  cfg.runtime_dir.clear();
  cfg.enabled = true;
  cfg.rtx_enabled = true;
  if (!backend_opt.empty()) {
    bool valid = false;
    cfg.backend = snl::config::parse_backend(backend_opt, &valid);
    if (!valid) {
      std::cerr << "Unknown backend: " << backend_opt << "\n";
      return 1;
    }
    cfg.runtime_dll = (cfg.backend == snl::config::Backend::ShaderApiPreload) ? "shaderapidx9.dll" : "d3d9.dll";
  }
  std::string err;
  if (!snl::config::save_to_file(cfg_path, cfg, &err)) {
    std::cerr << "Error saving config.json: " << err << "\n";
    return 1;
  }
  std::cout << "Activated package '" << pkg_rel << "' (backend=" << snl::config::backend_name(cfg.backend) << ")\n";
  return 0;
}

int cmd_toggle(const fs::path& game_dir, bool rtx_on) {
  const auto cfg_path = game_dir / L"native-loader" / L"config.json";
  auto cr = snl::config::load_from_file(cfg_path);
  if (!cr.ok) {
    std::cerr << "Error reading config.json: " << cr.error << "\n";
    return 1;
  }
  auto cfg = cr.config;
  cfg.rtx_enabled = rtx_on;
  std::string err;
  if (!snl::config::save_to_file(cfg_path, cfg, &err)) {
    std::cerr << "Error saving config.json: " << err << "\n";
    return 1;
  }
  std::cout << "Set rtx_enabled=" << (rtx_on ? "true" : "false") << "\n";
  return 0;
}

int cmd_pack(const fs::path& pkg_dir, const std::string& id, const std::string& version,
             const std::string& backend, const std::string& entry_dll, const std::string& runtime_subdir) {
  if (!fs::is_directory(pkg_dir)) {
    std::cerr << "Error: package directory does not exist.\n";
    return 1;
  }
  snl::manifest::Manifest m;
  m.id = id;
  m.version = version;
  m.arch = "x86";
  m.backend = backend;
  m.entry_dll = entry_dll;
  m.runtime_subdir = runtime_subdir;

  for (const auto& entry : fs::recursive_directory_iterator(pkg_dir)) {
    if (!entry.is_regular_file()) continue;
    if (entry.path().filename() == L"manifest.json") continue;
    const auto rel = fs::relative(entry.path(), pkg_dir);
    auto sz = snl::fs_util::file_size(entry.path());
    auto digest = snl::sha256::hash_file(entry.path());
    if (!sz || !digest) {
      std::cerr << "Error hashing " << wide_to_utf8(rel.generic_wstring()) << "\n";
      return 1;
    }
    m.files.push_back({wide_to_utf8(rel.generic_wstring()), *sz, *digest});
  }
  std::string err;
  if (!snl::manifest::write_manifest(pkg_dir / L"manifest.json", m, &err)) {
    std::cerr << "Error writing manifest.json: " << err << "\n";
    return 1;
  }
  std::cout << "Wrote manifest.json (" << m.files.size() << " files)\n";
  return 0;
}

int cmd_verify(const fs::path& pkg_dir) {
  auto ml = snl::manifest::load_from_file(pkg_dir / L"manifest.json");
  if (!ml.ok) {
    std::cerr << "Manifest load failed: " << ml.error << "\n";
    return 1;
  }
  auto vr = snl::manifest::verify_package(pkg_dir, ml.manifest, true);
  if (!vr.ok) {
    std::cerr << "Verify FAILED: " << vr.error << "\n";
    return 1;
  }
  std::cout << "Verify OK: " << ml.manifest.id << " " << ml.manifest.version
            << " (" << vr.checked << " files SHA-256 verified)\n";
  return 0;
}

}  // namespace

int wmain(int argc, wchar_t** argv) {
  if (argc < 2) {
    print_usage();
    return 1;
  }
  const std::string cmd = wide_to_utf8(argv[1]);
  if (cmd == "status" && argc >= 3) return cmd_status(argv[2]);
  if (cmd == "install" && argc >= 3) return cmd_install(argv[2]);
  if (cmd == "uninstall" && argc >= 3) return cmd_uninstall(argv[2]);
  if (cmd == "list" && argc >= 3) return cmd_list(argv[2]);
  if (cmd == "use" && argc >= 4) return cmd_use(argv[2], wide_to_utf8(argv[3]), argc >= 5 ? wide_to_utf8(argv[4]) : "");
  if (cmd == "off" && argc >= 3) return cmd_toggle(argv[2], false);
  if (cmd == "on" && argc >= 3) return cmd_toggle(argv[2], true);
  if (cmd == "pack" && argc >= 7) {
    return cmd_pack(argv[2], wide_to_utf8(argv[3]), wide_to_utf8(argv[4]),
                    wide_to_utf8(argv[5]), wide_to_utf8(argv[6]),
                    argc >= 8 ? wide_to_utf8(argv[7]) : "runtime");
  }
  if (cmd == "verify" && argc >= 3) return cmd_verify(argv[2]);
  print_usage();
  return 1;
}
