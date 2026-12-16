#!/usr/bin/env python3
"""Build ZGameClientEditor on Mac, reloading this project's open editor when possible."""
import configparser
import json
import os
from pathlib import Path
import secrets
import shutil
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
project = root / "ZGameClient.uproject"
binaries = root / "Binaries/Mac"
base = binaries / "libUnrealEditor-ZGameClient.dylib"


def engine_dir():
    if os.getenv("UE_ENGINE_DIR"):
        return Path(os.environ["UE_ENGINE_DIR"]).expanduser().resolve()
    key = json.loads(project.read_text())["EngineAssociation"].strip("{}")
    installs = configparser.ConfigParser(interpolation=None)
    installs.read(Path.home() / "Library/Application Support/Epic/UnrealEngine/Install.ini")
    location = installs.get("Installations", key, fallback=None)
    if not location:
        raise SystemExit("未找到工程关联的 UE，请用 UE_ENGINE_DIR 指定 Engine 目录。")
    return Path(location) / "Engine"


def loaded_modules(pid):
    result = subprocess.run(["/usr/sbin/lsof", "-nP", "-a", "-p", pid, "-d", "txt", "-Fn"],
                            capture_output=True, text=True)
    return {Path(line[1:]) for line in result.stdout.splitlines()
            if line.startswith("n" + str(base.with_suffix(""))) and line.endswith(".dylib")}


def sync_standalone(module):
    # Mac UBT can skip WriteMetadata on an incremental link. In that case a
    # fresh Standalone Game still opens the unsuffixed library. Replace its
    # directory entry atomically, never write into an editor's mapped file.
    manifest_file = binaries / "UnrealEditor.modules"
    previous = manifest_file.read_bytes()
    manifest = json.loads(previous)
    entry = manifest["Modules"]["ZGameClient"]
    if entry == module.name:
        return
    if entry != base.name:
        # An incremental link can also leave the previous numbered library in
        # the manifest. Advance only this project's old entry, never a newer build.
        old = binaries / entry
        if (old.parent != binaries or not old.stem.startswith(base.stem + "-")
                or not old.stem[len(base.stem) + 1:].isdigit() or old.suffix != base.suffix
                or (old.exists() and old.stat().st_mtime_ns >= module.stat().st_mtime_ns)):
            raise SystemExit(f"独立窗口的模块与本次编译不一致，请检查 UnrealEditor.modules 中的 {entry}")
        manifest["Modules"]["ZGameClient"] = module.name
        with tempfile.TemporaryDirectory(dir=binaries) as folder:
            update = Path(folder) / manifest_file.name
            update.write_text(json.dumps(manifest, indent=2) + "\n")
            if manifest_file.read_bytes() != previous:
                raise SystemExit("编译期间模块清单已被更新，未覆盖新清单。")
            update.replace(manifest_file)
        print(f"已同步独立窗口模块 {module.name}")
        return
    if not base.exists() or module.stat().st_mtime_ns > base.stat().st_mtime_ns:
        with tempfile.TemporaryDirectory(dir=binaries) as folder:
            copy = Path(folder) / base.name
            shutil.copy2(module, copy)
            copy.replace(base)
        print("已同步下一次启动的独立游戏窗口。")


def main():
    engine = engine_dir()
    editors = {}
    for marker in (engine / "Intermediate/EditorRuns").glob("*"):
        if marker.name.isdecimal():
            modules = loaded_modules(marker.name)
            if modules:
                editors[marker.name] = modules
    options = ["-NoHotReload"]
    if editors:
        # Ask UBT to link a fresh name even if a regular build already
        # compiled every source file or cleaned the previous reload state.
        while True:
            suffix = secrets.randbelow(9000) + 1000
            module = binaries / f"{base.stem}-{suffix}.dylib"
            if not module.exists() and not any(module in names for names in editors.values()):
                break
        options = ["-ForceHotReload", f"-ModuleWithSuffix=ZGameClient,{suffix}"]
    subprocess.run([engine / "Build/BatchFiles/Mac/Build.sh", "ZGameClientEditor", "Mac", "Development",
                    f"-Project={project}", "-WaitMutex", *options, "-NoUBA", "-NoUBALocal", "-MaxParallelActions=5"],
                   cwd=root, check=True)
    if not editors:
        return

    if not module.is_file():
        raise SystemExit(f"无法确认新模块 {module}")
    sync_standalone(module)
    for pid in editors:
        for _ in range(10):
            if module in loaded_modules(pid):
                print(f"编辑器 {pid} 已加载 {module.name}")
                break
            time.sleep(.4)
        else:
            if not module.exists():
                raise SystemExit("另一项编译清理了热重载模块，请等它完成后再运行本脚本。")
            print(f"编辑器 {pid} 暂未加载 {module.name}。在 Play 中请先停止，再查看 Output Log 的 HotReload 记录。")


if __name__ == "__main__":
    main()
