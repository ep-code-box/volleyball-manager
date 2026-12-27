#!/usr/bin/env python3
"""공통 C 본체와 시험용 서명 APK를 만든다. 환경 경로는 환경변수로 바꿀 수 있다."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
ABI = "arm64-v8a"      # 엔진이 한 벌에 75MB 라 휴대폰·휴대기에 필요한 것만 넣는다


def run(args, **kwargs):
    subprocess.run([str(a) for a in args], cwd=ROOT, check=True, **kwargs)


def main():
    godot = os.environ.get("GODOT", "/Applications/Godot.app/Contents/MacOS/Godot")
    sdk = Path(os.environ.get("ANDROID_HOME", Path.home() / "Library/Android/sdk"))
    ndk = Path(os.environ.get("ANDROID_NDK", sdk / "ndk/28.2.13676358"))
    java = Path(os.environ.get("JAVA_HOME", "/Library/Java/JavaVirtualMachines/temurin-21.jdk/Contents/Home"))
    for path in (sdk / "platform-tools/adb", java / "bin/java", ndk / "source.properties"):
        if not path.is_file():
            raise SystemExit(f"빌드 도구가 없습니다: {path}")
    run(["python3", "nds/tools/setver.py"])
    run(["make", "-C", "native", "android", f"ANDROID_NDK={ndk}", f"ANDROID_ABI={ABI}"])
    out = ROOT / "build/android"
    out.mkdir(parents=True, exist_ok=True)
    apk = out / "SpikeManager.apk"
    # 기존 APK는 새 내보내기가 성공한 뒤에만 직전본으로 옮긴다.
    with tempfile.TemporaryDirectory(prefix="spike-apk-") as folder:
        temp = Path(folder)
        env = {**os.environ, "JAVA_HOME": str(java), "ANDROID_HOME": str(sdk), "SPIKE_SAVE": "-"}
        version = subprocess.check_output([godot, "--version"], text=True).strip()
        match = re.match(r"(\d+\.\d+)", version)
        if not match:
            raise SystemExit(f"Godot 버전을 읽을 수 없습니다: {version}")
        settings = Path.home() / f"Library/Application Support/Godot/editor_settings-{match[1]}.tres"
        if not settings.is_file():
            run([godot, "--headless", "--editor", "--path", ROOT, "--log-file", temp / "configure.log", "--quit"], env=env, timeout=90)
        text = settings.read_text()
        for key, path in (("android_sdk_path", sdk), ("java_sdk_path", java)):
            line = f"export/android/{key} = {json.dumps(str(path), ensure_ascii=False)}"
            text, count = re.subn(rf"^export/android/{key}\s*=.*$", lambda _: line, text, flags=re.MULTILINE)
            if not count:
                text = text.replace("[resource]", "[resource]\n" + line, 1)
        settings.write_text(text)
        pending = temp / "SpikeManager.apk"
        run([godot, "--headless", "--path", ROOT, "--log-file", temp / "export.log", "--export-debug", "Android", pending], env=env, timeout=300)
        if not pending.is_file():
            raise SystemExit("APK가 생성되지 않았습니다.")
        with zipfile.ZipFile(pending) as archive:
            libs = {n.split("/")[1] for n in archive.namelist() if n.startswith("lib/")}
            if f"lib/{ABI}/libspike.so" not in archive.namelist() or libs != {ABI}:
                raise SystemExit(f"APK에 든 기기 종류가 다릅니다: {libs}")
        if apk.exists():
            shutil.copy2(apk, out / "SpikeManager.previous.apk")
        shutil.move(pending, apk)
    print(f"APK 생성: {apk} ({apk.stat().st_size:,}바이트)")


if __name__ == "__main__":
    main()
