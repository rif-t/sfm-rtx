#include "core/cmdline.h"
#include "core/config.h"
#include "core/fs_util.h"
#include "core/json.h"
#include "core/manifest.h"
#include "core/sha256.h"
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <string>

int main() {
  // JSON parse & dump round-trip
  auto jp = snl::json::parse(R"({"enabled":true,"num":42,"arr":["a","b"],"nested":{"k":"v\n"}})");
  assert(jp.ok && jp.value.is_object());
  assert(jp.value.get("enabled")->as_bool() == true);
  assert(jp.value.get("num")->as_int() == 42);
  assert(jp.value.get("arr")->as_array().size() == 2);
  assert(jp.value.get("nested")->get("k")->as_string() == "v\n");

  // SHA-256 of "abc"
  auto h = snl::sha256::hash_bytes("abc", 3);
  assert(h.has_value());
  assert(*h == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  // Safe relative paths
  assert(snl::fs_util::is_safe_relative("runtime/d3d9.dll"));
  assert(!snl::fs_util::is_safe_relative("../evil.dll"));
  assert(!snl::fs_util::is_safe_relative("C:\\Windows\\system32\\kernel32.dll"));
  assert(!snl::fs_util::is_safe_relative("/etc/passwd"));

  // Command line flags
  assert(snl::cmdline::has_flag(L"sfm.exe -nortx -window", L"-nortx"));
  assert(!snl::cmdline::has_flag(L"sfm.exe -window", L"-nortx"));
  auto b = snl::cmdline::get_option_value(L"sfm.exe -sfmbackend shaderapi-preload", L"-sfmbackend");
  assert(b.has_value() && *b == "shaderapi-preload");

  // Config round-trip
  const auto tmp = std::filesystem::temp_directory_path() / L"snl_test_core";
  std::filesystem::create_directories(tmp);
  const auto cfg_path = tmp / L"config.json";
  snl::config::Config c;
  c.backend = snl::config::Backend::ShaderApiPreload;
  c.active_package = "sourcept/0.1.0";
  c.runtime_dll = "shaderapidx9.dll";
  c.extra_env["FOO"] = "BAR";
  std::string err;
  assert(snl::config::save_to_file(cfg_path, c, &err));
  auto loaded = snl::config::load_from_file(cfg_path);
  assert(loaded.ok);
  assert(loaded.config.backend == snl::config::Backend::ShaderApiPreload);
  assert(loaded.config.active_package == "sourcept/0.1.0");
  assert(loaded.config.extra_env.at("FOO") == "BAR");

  // Manifest verify (valid + tampered)
  const auto pkg = tmp / L"pkg";
  std::filesystem::create_directories(pkg / L"runtime");
  assert(snl::fs_util::write_text_file_atomic(pkg / L"runtime" / L"d3d9.dll", "hello", &err));
  snl::manifest::Manifest m;
  m.id = "test";
  m.version = "1.0.0";
  m.arch = "x86";
  m.files.push_back({"runtime/d3d9.dll", 5, *snl::sha256::hash_bytes("hello", 5)});
  assert(snl::manifest::verify_package(pkg, m, true).ok);
  assert(snl::fs_util::write_text_file_atomic(pkg / L"runtime" / L"d3d9.dll", "Hxllo", &err));
  assert(!snl::manifest::verify_package(pkg, m, true).ok);

  std::error_code ec;
  std::filesystem::remove_all(tmp, ec);
  std::printf("test_core PASSED\n");
  return 0;
}
