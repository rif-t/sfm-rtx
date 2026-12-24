#!/usr/bin/env python3
"""End-to-end tests for sfm-native-loader against a fake 32-bit SFM install."""

import argparse
import json
import shutil
import subprocess
import sys
from pathlib import Path


def run(cmd, cwd=None):
    res = subprocess.run([str(c) for c in cmd], cwd=cwd, capture_output=True, text=True)
    if res.returncode != 0:
        print(f"CMD FAILED ({res.returncode}): {cmd}")
        print("STDOUT:", res.stdout)
        print("STDERR:", res.stderr)
        sys.exit(1)
    return res.stdout


def setup_fake_sfm(work: Path, dist: Path, fixtures: Path) -> Path:
    if work.exists():
        shutil.rmtree(work)
    game = work / "game"
    bin_dir = game / "bin"
    bin_dir.mkdir(parents=True)
    shutil.copy2(fixtures / "e2e_host" / "sfm_test_host.exe", game / "sfm_test_host.exe")
    shutil.copy2(fixtures / "e2e_host" / "launcher.dll", bin_dir / "launcher.dll")
    shutil.copy2(fixtures / "e2e_stock" / "d3d9.dll", bin_dir / "d3d9.dll")

    # Install loader using sfm-nlctl.exe
    nlctl = dist / "sfm-nlctl.exe"
    run([nlctl, "install", game])

    # Create a fake RTX Remix package
    remix_pkg = game / "native-loader" / "packages" / "remix" / "1.0.0"
    (remix_pkg / "runtime").mkdir(parents=True)
    shutil.copy2(fixtures / "e2e_runtime" / "d3d9.dll", remix_pkg / "runtime" / "d3d9.dll")
    (remix_pkg / "rtx.layer.conf").write_text("rtx.enable = True\n", encoding="utf-8")
    run([nlctl, "pack", remix_pkg, "remix", "1.0.0", "d3d9-preload", "d3d9.dll", "runtime"])
    run([nlctl, "verify", remix_pkg])

    # Create a fake SourcePT package
    spt_pkg = game / "native-loader" / "packages" / "sourcept" / "0.1.0"
    (spt_pkg / "runtime").mkdir(parents=True)
    shutil.copy2(fixtures / "e2e_shaderapi" / "shaderapidx9.dll", spt_pkg / "runtime" / "shaderapidx9.dll")
    run([nlctl, "pack", spt_pkg, "sourcept", "0.1.0", "shaderapi-preload", "shaderapidx9.dll", "runtime"])
    run([nlctl, "verify", spt_pkg])
    return game


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dist", type=Path, required=True)
    ap.add_argument("--fixtures", type=Path, required=True)
    ap.add_argument("--work", type=Path, required=True)
    args = ap.parse_args()

    nlctl = args.dist / "sfm-nlctl.exe"
    game = setup_fake_sfm(args.work, args.dist, args.fixtures)
    host = game / "sfm_test_host.exe"
    cfg_path = game / "native-loader" / "config.json"

    # 1. d3d9-preload active -> preloaded REMIX_RUNTIME_D3D9 overrides STOCK_D3D9 without deleting stock file
    run([nlctl, "use", game, "remix/1.0.0", "d3d9-preload"])
    cfg = json.loads(cfg_path.read_text(encoding="utf-8"))
    cfg["rtx_config"] = "native-loader/packages/remix/1.0.0/rtx.layer.conf"
    cfg["extra_env"] = {"TEST_EXTRA_ENV": "HELLO_SFM"}
    cfg_path.write_text(json.dumps(cfg, indent=2), encoding="utf-8")

    out = run([host], cwd=game)
    assert "STATUS=active" in out, out
    assert "D3D9_TAG=REMIX_RUNTIME_D3D9" in out, out
    assert "ENV_TEST_EXTRA_ENV=HELLO_SFM" in out, out
    assert "ENV_DXVK_RTX_CONFIG_FILE=" in out, out
    assert "LAUNCHER_MAIN_OK" in out, out
    assert (game / "bin" / "d3d9.dll").exists(), "stock d3d9.dll must remain untouched"
    print("[PASS] d3d9-preload active")

    # 2. -nortx flag -> stock d3d9.dll loads
    out = run([host, "-nortx"], cwd=game)
    assert "STATUS=passthrough" in out, out
    assert "D3D9_TAG=STOCK_D3D9" in out, out
    print("[PASS] -nortx passthrough")

    # 3. -nonativeloader flag -> loader stays completely out
    out = run([host, "-nonativeloader"], cwd=game)
    assert "STATUS=disabled" in out, out
    assert "D3D9_TAG=STOCK_D3D9" in out, out
    print("[PASS] -nonativeloader disabled")

    # 4. shaderapi-preload mode -> redirects full-path shaderapidx9.dll load to SourcePT package
    run([nlctl, "use", game, "sourcept/0.1.0", "shaderapi-preload"])
    out = run([host], cwd=game)
    assert "STATUS=active" in out, out
    assert "SHADERAPI_TAG=SOURCEPT_SHADERAPI" in out, out
    print("[PASS] shaderapi-preload redirect")

    # 5. Missing runtime -> rollback cleanly, env var NOT leaked, LauncherMain still runs
    cfg = json.loads(cfg_path.read_text(encoding="utf-8"))
    cfg["active_package"] = "does_not_exist/9.9.9"
    cfg["extra_env"] = {"TEST_EXTRA_ENV": "SHOULD_ROLLBACK"}
    cfg_path.write_text(json.dumps(cfg, indent=2), encoding="utf-8")
    out = run([host], cwd=game)
    assert "STATUS=rolled_back" in out, out
    assert "ENV_TEST_EXTRA_ENV=" not in out, out
    assert "LAUNCHER_MAIN_OK" in out, out
    print("[PASS] transactional rollback")

    # 6. CLI status/list/off/uninstall
    out = run([nlctl, "list", game])
    assert "remix/1.0.0" in out and "sourcept/0.1.0" in out, out
    run([nlctl, "off", game])
    out = run([nlctl, "status", game])
    assert "rtx_enabled:    false" in out, out
    assert "preserved!" in out, out
    run([nlctl, "uninstall", game])
    assert not (game / "bin" / "wsock32.dll").exists()
    assert not (game / "bin" / "sfm_native_loader.dll").exists()
    assert (game / "bin" / "d3d9.dll").exists()
    print("[PASS] CLI lifecycle")

    print("ALL E2E TESTS PASSED")


if __name__ == "__main__":
    main()
