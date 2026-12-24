"""SaveEditHub: native Windows build, standard library only. Does not install software."""
import argparse
if __package__:
    from . import pack_modules
else:
    import pack_modules
from array import array
import hashlib
import io
import json
import os
from pathlib import Path
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.request
import wave
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BIN = ROOT / "build-tools" / "windows"
OUT = ROOT / "dist"
INSTALLER = "https://github.com/devkitPro/installer/releases/latest"
TOOLS = {
    "makerom.exe": ("3DSGuy/Project_CTR", "makerom-v0.19.0",
                    "makerom-v0.19.0-win_x86_64.zip", "makerom.exe", None),
    "bannertool.exe": ("Epicpkmn11/bannertool", "v1.2.2", "bannertool.zip",
                       "windows-x86_64/bannertool.exe",
                       "e4259c08fe8944ebadd5f4b96f9a8603e5427338074cfc46323fbbc3410d51ed")
}
LOG = None


def info(message):
    print(message, flush=True)
    if LOG:
        print(message, file=LOG, flush=True)


def windows_path(value):
    return Path(re.sub(r"^/([a-zA-Z])/", r"\1:/", value.strip('"')))


SDK_FILES = (
    "devkitARM/bin/arm-none-eabi-gcc.exe",
    "libctru/include/3ds.h", "libctru/include/citro2d.h", "libctru/include/citro3d.h",
    "libctru/lib/libctru.a", "libctru/lib/libcitro2d.a", "libctru/lib/libcitro3d.a",
)


def sdk_candidates():
    config = ROOT / "devkitpro-path.txt"
    if config.is_file():
        value = config.read_text(encoding="utf-8-sig").strip()
        if value:
            yield windows_path(os.path.expandvars(value))
    for key in ("DEVKITPRO", "DEVKITARM", "CTRULIB"):
        if os.getenv(key):
            yield windows_path(os.environ[key])
    yield ROOT / "devkitPro"
    for base in ("C:/", "D:/", "E:/"):
        yield Path(base) / "devkitPro"
    if os.name == "nt":
        import ctypes
        drive_type = ctypes.windll.kernel32.GetDriveTypeW
        drive_type.argtypes = [ctypes.c_wchar_p]
        drive_type.restype = ctypes.c_uint
        for letter in "FGHIJKLMNOPQRSTUVWXYZ":
            if drive_type(letter + ":\\") == 3:
                yield Path(letter + ":/devkitPro")
        import winreg
        for hive in (winreg.HKEY_LOCAL_MACHINE, winreg.HKEY_CURRENT_USER):
            for view in (winreg.KEY_WOW64_32KEY, winreg.KEY_WOW64_64KEY):
                try:
                    with winreg.OpenKey(hive, r"SOFTWARE\devkitPro", 0, winreg.KEY_READ | view) as key:
                        for name in ("InstallDir", "InstallLocation", ""):
                            try:
                                location = winreg.QueryValueEx(key, name)[0]
                                if isinstance(location, str) and location:
                                    yield windows_path(location)
                            except OSError:
                                pass
                except OSError:
                    pass
    for key in ("ProgramFiles", "ProgramFiles(x86)", "LOCALAPPDATA", "USERPROFILE"):
        if os.getenv(key):
            yield Path(os.environ[key]) / "devkitPro"
    found = shutil.which("arm-none-eabi-gcc.exe")
    if found:
        yield Path(found).resolve().parent


def find_sdk():
    seen = set()
    partial = []
    for path in sdk_candidates():
        if path.name.lower() == "bin" and path.parent.name.lower() == "devkitarm":
            path = path.parent
        if path.name.lower() in ("devkitarm", "libctru"):
            path = path.parent
        if path in seen:
            continue
        seen.add(path)
        if not path.is_dir():
            continue
        missing = [f for f in SDK_FILES if not (path / f).is_file()]
        if not missing:
            return path.resolve()
        partial.append((path, missing))
    if partial:
        for path, missing in partial:
            info("  検出したフォルダ  " + str(path))
            for f in missing:
                info("    不足  " + f)
        reason = "必要な部品がそろっていません。公式インストーラーで「3DS Development」を追加・更新してください。"
    else:
        info("  確認した場所  " + " / ".join(sorted(str(p) for p in seen)))
        reason = "devkitPro が見つかりません。公式インストーラーで「3DS Development」を選び、標準の C:\\devkitPro に導入してください。"
    raise RuntimeError(reason + "\n" + INSTALLER +
                       "\nダウンロードするのは Assets 内の devkitProUpdater-*.exe です。"
                       "\n導入済みなら、BATの隣に devkitpro-path.txt を作成し、インストール先を1行で記入してください。"
                       "\n準備後、Build-CIA.bat を再実行してください。")


def fetch(url):
    req = urllib.request.Request(url, headers={"User-Agent": "SaveEditHub-Windows-Builder"})
    with urllib.request.urlopen(req, timeout=60) as response:
        content = response.read(32 * 1024 * 1024 + 1)
        if len(content) > 32 * 1024 * 1024:
            raise ValueError("取得サイズが上限を超えています。")
        return content


def package_tool(name):
    repo, tag, archive, member, digest = TOOLS[name]
    dest = BIN / name
    if dest.is_file():
        return dest
    installed = shutil.which(name)
    if installed:
        return Path(installed).resolve()
    base = "https://github.com/" + repo + "/releases/"
    info("  " + name + " を取得中 … " + repo + " " + tag)
    try:
        if not digest:
            meta = json.loads(fetch(f"https://api.github.com/repos/{repo}/releases/tags/{tag}"))
            entry = next(x for x in meta["assets"] if x["name"] == archive)
            digest = (entry.get("digest") or "").removeprefix("sha256:")
        if not re.fullmatch("[a-fA-F0-9]{64}", digest):
            raise ValueError("配布元から SHA-256 を確認できません。")
        raw = fetch(base + "download/" + tag + "/" + archive)
        if hashlib.sha256(raw).hexdigest() != digest.lower():
            raise ValueError("SHA-256 が一致しません。")
        with zipfile.ZipFile(io.BytesIO(raw)) as z:
            matches = [x for x in z.infolist() if x.filename == member or
                       x.filename.endswith("/" + member)]
            if len(matches) != 1 or matches[0].file_size > 64 * 1024 * 1024:
                raise ValueError("配布ファイルの構成が異なります。")
            binary = z.read(matches[0])
        if binary[:2] != b"MZ":
            raise ValueError("Windows用ツールではありません。")
        BIN.mkdir(exist_ok=True, parents=True)
        with tempfile.TemporaryDirectory(dir=BIN) as tmp:
            local = Path(tmp) / name
            local.write_bytes(binary)
            local.rename(dest)
        return dest
    except Exception as ex:
        raise RuntimeError(f"{name} の自動取得に失敗しました。{ex}\n"
                           f"配布元 {base}tag/{tag}\n"
                           f"{archive} 内の {member} を確認のうえ、次の場所に置くこともできます。\n{dest}") from ex


def check_inputs():
    for name in ("SaveEditHub.rsf", "source/main.c", "source/lang.c", "source/lang.h", "source/lang/ja.ini", "source/lang/en.ini", "source/neppuu/labels.inc", "source/neppuu/lang/ja.ini", "source/neppuu/lang/en.ini", "source/neppuu/module.inc", "source/score.S", "source/editors.def",
                 "source/music.c", "source/music.h", "source/effects.def", "source/effects.inc",
                 "source/neppuu/editor.c", "source/neppuu/icons.inc", "source/neppuu/names.h",
                 "source/neppuu/save.h", "source/neppuu/render.inc", "source/neppuu/actions.inc",
                 "source/neppuu/catalog.inc", "source/neppuu/model.inc", "source/browser.inc",
                 "source/jp.inc", "source/banner.bin", "source/font.bin", "source/glyph.bin", "source/OFL.txt"):
        if not (ROOT / name).is_file():
            raise ValueError("ファイル不足。ZIP全体を展開してください。 " + name)
    for stem, size in (("icon", (48, 48)), ("banner", (256, 128))):
        path = ROOT / "assets" / (stem + ".png")
        png = path.read_bytes()
        if png[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", png[16:24]) != size:
            raise ValueError(f"{path.name} の画像サイズを確認してください。{size}")
    for stem in ("home", "menu"):
        src = ROOT / "assets" / (stem + ".wav")
        with wave.open(str(src), "rb") as reader:
            audio_rate(reader, stem, src.name)


def audio_rate(reader, kind, name):
    hz, frames = reader.getframerate(), reader.getnframes()
    if (reader.getsampwidth() != 2 or reader.getnchannels() not in (1, 2)
            or not 8000 <= hz <= 48000 or frames == 0):
        raise ValueError(f"{name} は8～48 kHzの16ビットPCM WAV（モノラルまたはステレオ）を使ってください。")
    # Prefer an exact factor of two for 44.1/48 kHz UI sounds.
    limit = 256 * 1024 if kind == "se" else 4194304
    ceiling = hz if kind == "menu" else min(hz, 22050 if hz == 44100 else 24000)
    for rate in (ceiling, 32000, 24000, 22050, 16000, 12000, 11025, 8000):
        if rate <= ceiling and max(1, frames * rate // hz) * 2 + 44 <= limit:
            return rate
    raise ValueError(f"{name} は8 kHzでも{limit // 1024} KiBを超えます。音源を短くしてください。")


def prepare_wave(src, dst, kind):
    # Stage only in the temporary build tree. Drop metadata and retain duration.
    size = src.stat().st_size
    with wave.open(str(src), "rb") as reader:
        target = audio_rate(reader, kind, src.name)
        hz, channels = reader.getframerate(), reader.getnchannels()
        left = reader.getnframes()
        with wave.open(str(dst), "wb") as writer:
            writer.setparams((1, 2, target, 0, "NONE", ""))
            while left:
                n = min(left, hz)
                samples = array("h", reader.readframes(n))
                if len(samples) != n * channels:
                    raise ValueError(f"{src.name} の長さがヘッダーの値と一致しません。")
                if sys.byteorder != "little":
                    samples.byteswap()
                if channels == 1 and hz == target:
                    result = samples
                else:
                    result = array("h")
                    start = 0
                    count = n * target // hz
                    if not count and left == reader.getnframes():
                        count = 1
                    for i in range(1, count + 1):
                        end = (n if i == count else i * hz // target) * channels
                        result.append(round(sum(samples[start:end]) / (end - start)))
                        start = end
                if sys.byteorder != "little":
                    result.byteswap()
                writer.writeframesraw(result.tobytes())
                left -= n
    info(f"  {src.name}  {size/1024:.1f} → {dst.stat().st_size/1024:.1f} KiB  {target} Hz・モノラル")


def stage_audio(dest):
    info("  WAVは作業用コピーのみ変換します。")
    assets = ROOT / "assets"
    for kind in ("menu", "home"):
        prepare_wave(assets / (kind + ".wav"), dest / (kind + ".wav"), kind)
    (dest / "se").mkdir()
    for src in sorted((assets / "se").glob("*.wav")):
        dst = dest / "se" / src.name
        try:
            prepare_wave(src, dst, "se")
        except (ValueError, wave.Error, EOFError) as exc:
            dst.unlink(missing_ok=True)
            info(f"  効果音を除外  {src.name}  {exc or 'WAV形式を確認してください。'}")


def invoke(program, args, cwd, env, output):
    info("  " + program.name + " → " + output)
    proc = subprocess.run([str(program), *args], cwd=cwd, env=env, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, check=False)
    if proc.stdout:
        try:
            report = proc.stdout.decode("utf8")
        except UnicodeDecodeError:
            report = proc.stdout.decode("cp932", errors="replace")
        info(report.rstrip())
    target = cwd / output
    if proc.returncode or not target.is_file() or not target.stat().st_size:
        raise RuntimeError(f"{output} の生成に失敗しました（終了コード {proc.returncode}）。")


def check_launch_logo(cia):
    # SaveEditHub uses a single unencrypted NCCH with the logo outside ExeFS.
    with cia.open("rb") as f:
        header = f.read(32)
        if len(header) != 32 or struct.unpack_from("<I", header)[0] != 0x2020:
            raise ValueError("CIAヘッダーを確認できませんでした。出力ファイルは更新していません。")
        sizes = struct.unpack_from("<I4xIII", header)
        start = sum((size + 63) & ~63 for size in sizes)
        f.seek(start)
        ncch = f.read(512)
        if len(ncch) != 512 or ncch[256:260] != b"NCCH":
            raise ValueError("CIA内の実行ファイルを確認できません。")
        offset, blocks, exefs = struct.unpack_from("<III", ncch, 0x198)
        if not blocks or offset < 5 or offset + blocks > exefs or start + exefs * 512 > cia.stat().st_size:
            raise ValueError("起動ロゴがないか、配置が不正です。出力ファイルは更新していません。")
        info(f"  起動ロゴ確認済み  {blocks * 512} バイト")


def build(sdk, makerom, banner, only_3dsx=False):
    env = os.environ.copy()
    gcc = sdk / "devkitARM/bin/arm-none-eabi-gcc.exe"
    ctr = sdk / "libctru"
    env.update(DEVKITPRO=sdk.as_posix(), DEVKITARM=gcc.parents[1].as_posix(),
               PATH=str(gcc.parent) + os.pathsep + str(sdk / "tools/bin") + os.pathsep + env["PATH"])
    with tempfile.TemporaryDirectory(prefix="SaveEditHub-") as folder:
        work = Path(folder)
        # Relative ASCII paths keep the Japanese project directory away from native tools.
        shutil.copytree(ROOT / "source", work / "source")
        (work / "assets").mkdir()
        stage_audio(work / "assets")
        for name in ("icon.png", "banner.png"):
            shutil.copyfile(ROOT / "assets" / name, work / "assets" / name)
        shutil.copyfile(ROOT / "SaveEditHub.rsf", work / "SaveEditHub.rsf")
        sources = sorted(p.relative_to(work).as_posix() for p in (work / "source").rglob("*.c"))
        info("[3/5] 3DS用のプログラムをコンパイル")
        invoke(gcc, ["-march=armv6k", "-mtune=mpcore", "-mfloat-abi=hard", "-mtp=soft",
                     "-std=gnu11", "-O2", "-Wall", "-Wextra", "-D__3DS__", "-DARM11",
                     "-I" + (ctr / "include").as_posix(), "-ffunction-sections", "-fdata-sections",
                     "-specs=3dsx.specs", "-Wl,--gc-sections", *sources, "source/score.S",
                     "-o", "SaveEditHub.elf", "-L" + (ctr / "lib").as_posix(),
                     "-lcitro2d", "-lcitro3d", "-lctru", "-lm"], work, env, "SaveEditHub.elf")
        info("[4/5] HOMEメニュー用のアイコンと選択音を作成")
        invoke(banner, ["makesmdh", "-s", "SaveEditHub", "-l", "SaveEditHub", "-p", " ",
                        "-i", "assets/icon.png", "-o", "SaveEditHub.smdh"], work, env, "SaveEditHub.smdh")
        invoke(banner, ["makebanner", "-i", "assets/banner.png", "-a", "assets/home.wav",
                        "-o", "SaveEditHub.bnr"], work, env, "SaveEditHub.bnr")
        if only_3dsx:
            converter = sdk / "tools/bin/3dsxtool.exe"
            invoke(converter, ["SaveEditHub.elf", "SaveEditHub.3dsx", "--smdh=SaveEditHub.smdh"], work, env, "SaveEditHub.3dsx")
            pack_modules.package(OUT)
            shutil.copyfile(work/"SaveEditHub.3dsx", OUT/"SaveEditHub.3dsx")
            info("[5/5] 3DSX とモジュールの生成完了")
            return
        info("[5/5] CIAを作成")
        invoke(makerom, ["-f", "cia", "-o", "SaveEditHub.cia", "-target", "t", "-desc", "app:4",
                         "-rsf", "SaveEditHub.rsf", "-elf", "SaveEditHub.elf", "-icon", "SaveEditHub.smdh",
                         "-banner", "SaveEditHub.bnr"], work, env, "SaveEditHub.cia")
        cia = work / "SaveEditHub.cia"
        check_launch_logo(cia)
        pack_modules.package(OUT)
        OUT.mkdir(exist_ok=True)
        converter = sdk / "tools/bin/3dsxtool.exe"
        if converter.is_file():
            invoke(converter, ["SaveEditHub.elf", "SaveEditHub.3dsx", "--smdh=SaveEditHub.smdh"], work, env, "SaveEditHub.3dsx")
            shutil.copyfile(work / "SaveEditHub.3dsx", OUT / "SaveEditHub.3dsx")
        with tempfile.TemporaryDirectory(dir=OUT) as stage:
            tmp = Path(stage) / cia.name
            shutil.copyfile(cia, tmp)
            tmp.replace(OUT / cia.name)
        info("\n生成完了  " + str(OUT / cia.name))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--no-pause", action="store_true")
    parser.add_argument("--check", action="store_true", help="Check local files only")
    parser.add_argument("--3dsx-only", dest="only_3dsx", action="store_true")
    args = parser.parse_args()
    info("[1/5] ソースと音源を確認")
    check_inputs()
    info("[2/5] devkitPro と作成ツールを確認")
    sdk = find_sdk()
    info("  devkitPro  " + str(sdk))
    if args.check:
        for name in TOOLS:
            ready = (BIN / name).is_file() or shutil.which(name)
            info("  " + name + ("  検出済み" if ready else "  ビルド時に取得"))
        return
    build(sdk, None if args.only_3dsx else package_tool("makerom.exe"), package_tool("bannertool.exe"), args.only_3dsx)


if __name__ == "__main__":
    try:
        with (ROOT / "Build-CIA.log").open("w", encoding="utf-8-sig") as LOG:
            try:
                main()
            except Exception as error:
                info("\n[エラー] " + str(error))
                info("ログ  " + str(ROOT / "Build-CIA.log"))
                sys.exit(1)
    except OSError as error:
        print("ログを作成できません。書き込み可能な場所に展開してください。", error)
        sys.exit(1)
