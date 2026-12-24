#include "core/config.h"
#include "core/fs_util.h"
#include "core/json.h"

namespace snl::config {

std::string backend_name(Backend b) {
  switch (b) {
    case Backend::ShaderApiPreload: return "shaderapi-preload";
    case Backend::D3d9Preload:
    default: return "d3d9-preload";
  }
}

Backend parse_backend(const std::string& name, bool* valid) {
  if (valid) *valid = true;
  if (name == "d3d9-preload" || name == "d3d9" || name == "remix") return Backend::D3d9Preload;
  if (name == "shaderapi-preload" || name == "shaderapi" || name == "sourcept") return Backend::ShaderApiPreload;
  if (valid) *valid = false;
  return Backend::D3d9Preload;
}

LoadResult load_from_file(const std::filesystem::path& path) {
  LoadResult res;
  if (!std::filesystem::exists(path)) {
    // Missing config is fine: defaults keep the loader safe and inert until configured.
    res.ok = true;
    res.config.from_file = false;
    return res;
  }
  auto text = fs_util::read_text_file(path);
  if (!text.has_value()) {
    res.ok = false;
    res.error = "unable to read config.json";
    return res;
  }
  auto parsed = json::parse(*text);
  if (!parsed.ok || !parsed.value.is_object()) {
    res.ok = false;
    res.error = parsed.ok ? "config.json root must be an object" : parsed.error;
    return res;
  }

  Config c;
  c.from_file = true;
  const auto& v = parsed.value;
  if (auto* x = v.get("schema"); x && x->is_number()) c.schema = static_cast<int>(x->as_int(1));
  if (auto* x = v.get("enabled"); x && x->is_bool()) c.enabled = x->as_bool();
  if (auto* x = v.get("rtx_enabled"); x && x->is_bool()) c.rtx_enabled = x->as_bool();
  if (auto* x = v.get("backend"); x && x->is_string()) {
    bool valid = false;
    c.backend = parse_backend(x->as_string(), &valid);
    if (!valid) {
      res.ok = false;
      res.error = "unknown backend: " + x->as_string();
      return res;
    }
  }
  if (auto* x = v.get("active_package"); x && x->is_string()) c.active_package = x->as_string();
  if (auto* x = v.get("runtime_dir"); x && x->is_string()) c.runtime_dir = x->as_string();
  if (auto* x = v.get("runtime_dll"); x && x->is_string() && !x->as_string().empty()) {
    c.runtime_dll = x->as_string();
  } else if (c.backend == Backend::ShaderApiPreload) {
    c.runtime_dll = "shaderapidx9.dll";
  }
  if (auto* x = v.get("preload_system_vulkan"); x && x->is_bool()) c.preload_system_vulkan = x->as_bool();
  if (auto* x = v.get("preload_dlls"); x && x->is_array()) {
    for (const auto& item : x->as_array()) {
      if (item.is_string() && !item.as_string().empty()) c.preload_dlls.push_back(item.as_string());
    }
  }
  if (auto* x = v.get("dxvk_config"); x && x->is_string()) c.dxvk_config = x->as_string();
  if (auto* x = v.get("rtx_config"); x && x->is_string()) c.rtx_config = x->as_string();
  if (auto* x = v.get("extra_env"); x && x->is_object()) {
    for (const auto& [k, val] : x->as_object()) {
      if (val.is_string()) c.extra_env[k] = val.as_string();
    }
  }
  if (auto* x = v.get("extra_args"); x && x->is_array()) {
    for (const auto& item : x->as_array()) {
      if (item.is_string() && !item.as_string().empty()) c.extra_args.push_back(item.as_string());
    }
  }
  if (auto* x = v.get("borderless_window"); x && x->is_bool()) c.borderless_window = x->as_bool();
  if (auto* x = v.get("allow_shaderapi_redirect"); x && x->is_bool()) c.allow_shaderapi_redirect = x->as_bool();
  if (auto* x = v.get("log_file"); x && x->is_string() && !x->as_string().empty()) c.log_file = x->as_string();

  res.ok = true;
  res.config = std::move(c);
  return res;
}

bool save_to_file(const std::filesystem::path& path, const Config& c, std::string* error) {
  json::Object obj;
  obj["schema"] = json::Value{static_cast<double>(c.schema)};
  obj["enabled"] = json::Value{c.enabled};
  obj["rtx_enabled"] = json::Value{c.rtx_enabled};
  obj["backend"] = json::Value{backend_name(c.backend)};
  obj["active_package"] = json::Value{c.active_package};
  obj["runtime_dir"] = json::Value{c.runtime_dir};
  obj["runtime_dll"] = json::Value{c.runtime_dll};
  obj["preload_system_vulkan"] = json::Value{c.preload_system_vulkan};
  json::Array pdlls;
  for (const auto& s : c.preload_dlls) pdlls.push_back(json::Value{s});
  obj["preload_dlls"] = json::Value{std::move(pdlls)};
  obj["dxvk_config"] = json::Value{c.dxvk_config};
  obj["rtx_config"] = json::Value{c.rtx_config};
  json::Object env;
  for (const auto& [k, v] : c.extra_env) env[k] = json::Value{v};
  obj["extra_env"] = json::Value{std::move(env)};
  json::Array args;
  for (const auto& s : c.extra_args) args.push_back(json::Value{s});
  obj["extra_args"] = json::Value{std::move(args)};
  obj["borderless_window"] = json::Value{c.borderless_window};
  obj["allow_shaderapi_redirect"] = json::Value{c.allow_shaderapi_redirect};
  obj["log_file"] = json::Value{c.log_file};
  return fs_util::write_text_file_atomic(path, json::dump(json::Value{std::move(obj)}, 2), error);
}

}  // namespace snl::config
