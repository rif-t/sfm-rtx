#include "core/manifest.h"
#include "core/fs_util.h"
#include "core/json.h"
#include "core/sha256.h"
#include <algorithm>
#include <cctype>

namespace snl::manifest {
namespace {
std::string to_lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}
}  // namespace

LoadResult load_from_file(const std::filesystem::path& path) {
  LoadResult res;
  auto text = fs_util::read_text_file(path, 8 * 1024 * 1024);
  if (!text.has_value()) {
    res.error = "cannot read manifest.json";
    return res;
  }
  auto parsed = json::parse(*text);
  if (!parsed.ok || !parsed.value.is_object()) {
    res.error = parsed.ok ? "manifest.json root must be an object" : parsed.error;
    return res;
  }
  const auto& v = parsed.value;
  Manifest m;
  if (auto* x = v.get("schema"); x && x->is_number()) m.schema = static_cast<int>(x->as_int(1));
  if (auto* x = v.get("id"); x && x->is_string()) m.id = x->as_string();
  if (auto* x = v.get("version"); x && x->is_string()) m.version = x->as_string();
  if (auto* x = v.get("arch"); x && x->is_string()) m.arch = x->as_string();
  if (auto* x = v.get("backend"); x && x->is_string()) m.backend = x->as_string();
  if (auto* x = v.get("entry_dll"); x && x->is_string()) m.entry_dll = x->as_string();
  if (auto* x = v.get("runtime_subdir"); x && x->is_string()) m.runtime_subdir = x->as_string();
  if (auto* x = v.get("dxvk_config"); x && x->is_string()) m.dxvk_config = x->as_string();
  if (auto* x = v.get("rtx_config"); x && x->is_string()) m.rtx_config = x->as_string();
  if (auto* x = v.get("preload_dlls"); x && x->is_array()) {
    for (const auto& item : x->as_array()) {
      if (item.is_string() && !item.as_string().empty()) m.preload_dlls.push_back(item.as_string());
    }
  }
  if (auto* x = v.get("files"); x && x->is_array()) {
    for (const auto& item : x->as_array()) {
      if (!item.is_object()) continue;
      FileEntry fe;
      if (auto* p = item.get("path"); p && p->is_string()) fe.path = p->as_string();
      if (auto* s = item.get("size"); s && s->is_number()) fe.size = static_cast<std::uint64_t>(s->as_int(0));
      if (auto* h = item.get("sha256"); h && h->is_string()) fe.sha256 = to_lower(h->as_string());
      if (!fs_util::is_safe_relative(fe.path)) {
        res.error = "manifest contains unsafe path: " + fe.path;
        return res;
      }
      m.files.push_back(std::move(fe));
    }
  }
  if (m.arch != "x86") {
    res.error = "package arch must be 'x86' for Source Filmmaker (got '" + m.arch + "')";
    return res;
  }
  res.ok = true;
  res.manifest = std::move(m);
  return res;
}

VerifyResult verify_package(const std::filesystem::path& package_dir, const Manifest& m, bool check_hashes) {
  VerifyResult vr;
  if (!fs_util::is_safe_relative(m.runtime_subdir) && !m.runtime_subdir.empty()) {
    vr.error = "unsafe runtime_subdir in manifest";
    return vr;
  }
  for (const auto& fe : m.files) {
    if (!fs_util::is_safe_relative(fe.path)) {
      vr.error = "unsafe file path: " + fe.path;
      return vr;
    }
    const auto full = package_dir / fs_util::utf8_to_wide(fe.path);
    if (fs_util::is_reparse_point(full)) {
      vr.error = "reparse point refused: " + fe.path;
      return vr;
    }
    const auto sz = fs_util::file_size(full);
    if (!sz.has_value()) {
      vr.error = "missing file: " + fe.path;
      return vr;
    }
    if (*sz != fe.size) {
      vr.error = "size mismatch for " + fe.path + " (expected " + std::to_string(fe.size) +
                 ", got " + std::to_string(*sz) + ")";
      return vr;
    }
    if (check_hashes && !fe.sha256.empty()) {
      const auto digest = sha256::hash_file(full);
      if (!digest.has_value() || *digest != to_lower(fe.sha256)) {
        vr.error = "sha256 mismatch for " + fe.path;
        return vr;
      }
    }
    ++vr.checked;
  }
  vr.ok = true;
  return vr;
}

bool write_manifest(const std::filesystem::path& path, const Manifest& m, std::string* error) {
  json::Object obj;
  obj["schema"] = json::Value{static_cast<double>(m.schema)};
  obj["id"] = json::Value{m.id};
  obj["version"] = json::Value{m.version};
  obj["arch"] = json::Value{m.arch};
  obj["backend"] = json::Value{m.backend};
  obj["entry_dll"] = json::Value{m.entry_dll};
  obj["runtime_subdir"] = json::Value{m.runtime_subdir};
  if (!m.dxvk_config.empty()) obj["dxvk_config"] = json::Value{m.dxvk_config};
  if (!m.rtx_config.empty()) obj["rtx_config"] = json::Value{m.rtx_config};
  json::Array pdlls;
  for (const auto& s : m.preload_dlls) pdlls.push_back(json::Value{s});
  obj["preload_dlls"] = json::Value{std::move(pdlls)};
  json::Array files;
  for (const auto& fe : m.files) {
    json::Object fo;
    fo["path"] = json::Value{fe.path};
    fo["size"] = json::Value{static_cast<double>(fe.size)};
    fo["sha256"] = json::Value{fe.sha256};
    files.push_back(json::Value{std::move(fo)});
  }
  obj["files"] = json::Value{std::move(files)};
  return fs_util::write_text_file_atomic(path, json::dump(json::Value{std::move(obj)}, 2), error);
}

}  // namespace snl::manifest
