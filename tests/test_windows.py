"""Offline checks of the Windows wrapper. No external programs or real CIA produced."""
from pathlib import Path
import hashlib, io, struct, tempfile, unittest, zipfile, subprocess
from unittest.mock import patch
import sys
sys.path.insert(0,str(Path(__file__).resolve().parents[1] / "tools"))
import build_windows as win
import build_tls


class Wrapper(unittest.TestCase):
    def test_assets(self):
        win.check_inputs()

    def test_module_sdk_fallback(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            tools = ("devkitARM/bin/arm-none-eabi-gcc.exe",
                     "devkitARM/bin/arm-none-eabi-objcopy.exe")
            (root / "devkitARM/bin").mkdir(parents=True)
            for tool in tools:
                (root / tool).touch()
            with patch.object(win, "sdk_candidates", return_value=[root/"missing", root]):
                self.assertEqual(win.find_sdk(tools), root.resolve())

    def test_wav_staging(self):
        src = win.ROOT / "assets/home.wav"
        before = src.read_bytes()
        with tempfile.TemporaryDirectory() as d, patch.object(win, "info"):
            dst = Path(d) / "staged.wav"
            win.prepare_wave(src, dst, "home")
            with win.wave.open(str(src)) as old, win.wave.open(str(dst)) as new:
                self.assertEqual(new.getnchannels(), 1)
                self.assertLessEqual(new.getframerate(), 24000)
                self.assertLessEqual(dst.stat().st_size, len(before))
                self.assertAlmostEqual(old.getnframes()/old.getframerate(),
                                       new.getnframes()/new.getframerate(),
                                       delta=1/new.getframerate())
            self.assertEqual(src.read_bytes(), before)

    def test_effect_rate_limits(self):
        from unittest.mock import Mock
        reader = Mock()
        reader.getframerate.return_value = 44100
        reader.getsampwidth.return_value = reader.getnchannels.return_value = 2
        for frames, rate in [(78848,22050), (441000,12000), (705600,8000)]:
            reader.getnframes.return_value = frames
            self.assertEqual(win.audio_rate(reader, "se", "test.wav"), rate)
        reader.getnframes.return_value = 17*44100
        with self.assertRaisesRegex(ValueError, "256 KiB"):
            win.audio_rate(reader, "se", "test.wav")

    def test_sdk_diagnostics(self):
        with tempfile.TemporaryDirectory() as d:
            root = Path(d)
            kit = root / "開発 環境" / "devkitPro"
            with patch.object(win, "sdk_candidates", return_value=[kit]):
                with self.assertRaisesRegex(RuntimeError, "見つかりません"):
                    win.find_sdk()
                for name in win.SDK_FILES[:-1]:
                    f = kit / name
                    f.parent.mkdir(parents=True, exist_ok=True)
                    f.touch()
                with self.assertRaisesRegex(RuntimeError, "必要な部品"), patch.object(win, "info") as log:
                    win.find_sdk()
                self.assertIn(win.SDK_FILES[-1], str(log.call_args_list))
                (kit / win.SDK_FILES[-1]).touch()
                self.assertEqual(win.find_sdk(), kit.resolve())
            with patch.object(win, "ROOT", root):
                (root / "devkitpro-path.txt").write_text(str(kit / "devkitARM" / "bin"),encoding="utf-8-sig")
                self.assertEqual(win.find_sdk(), kit.resolve())

    def test_download_check(self):
        archive = io.BytesIO()
        with zipfile.ZipFile(archive,"w") as z:
            z.writestr("windows-x86_64/tool.exe",b"MZ-unit-test")
        blob=archive.getvalue()
        with tempfile.TemporaryDirectory() as d, patch.object(win,"BIN",Path(d)), patch.object(win,"fetch",return_value=blob):
            for ok in [False,True]:
                digest=hashlib.sha256(blob).hexdigest() if ok else "1"*64
                with patch.dict(win.TOOLS,{"test-savehub.exe":("x/y","tag","test.zip","windows-x86_64/tool.exe",digest)}):
                    if ok:
                        self.assertEqual(win.package_tool("test-savehub.exe").read_bytes(),b"MZ-unit-test")
                    else:
                        with self.assertRaises(RuntimeError):
                            win.package_tool("test-savehub.exe")
                        self.assertFalse((Path(d)/"test-savehub.exe").exists())

    def test_commands_and_output_protection(self):
        # Simulate process exit codes and file writes to exercise the wrapper only.
        with tempfile.TemporaryDirectory(prefix="作業 用 ") as d, patch.object(win,"OUT",Path(d)):
            path = Path(d)/"SaveEditHub.cia"
            path.write_bytes(b"previous")
            for mode in ["fail","bad-header","no-csnd","no-logo","ok"]:
                calls=[]
                def run(args, cwd, **kw):
                    calls.append(args)
                    name=args[args.index("-o")+1]
                    if name=="SaveEditHub.elf":
                        self.assertNotIn("source/IEGO2/editor.c",args)
                        self.assertTrue((cwd/"assets/menu.wav").is_file())
                    if name=="SaveEditHub.cia" and mode=="fail":
                        return subprocess.CompletedProcess(args,1,b"expected failure")
                    content=b"test"
                    if name=="SaveEditHub.cia" and mode in ("no-csnd","no-logo","ok"):
                        content=bytearray(0x2040+7*512)
                        struct.pack_into("<I",content,0,0x2020)
                        content[0x2140:0x2144]=b"NCCH"
                        struct.pack_into("<III",content,0x2040+0x198,5,int(mode!="no-logo"),6)
                        if mode!="no-csnd":
                            for offset in (0x250,0x650):
                                start=0x2240+offset
                                content[start:start+8]=b"csnd:SND"
                    (cwd/name).write_bytes(content)
                    return subprocess.CompletedProcess(args,0,b"")
                with patch.object(win.subprocess,"run",side_effect=run), patch.object(win,"verify_home"), patch.object(build_tls,"build",return_value=win.ROOT/"vendor"), patch.object(build_tls,"anchors"):
                    params=(Path(d),Path("makerom.exe"),Path("bannertool.exe"))
                    if mode!="ok":
                        with self.assertRaises((RuntimeError,ValueError)):
                            win.build(*params)
                        self.assertEqual(path.read_bytes(),b"previous")
                    else:
                        win.build(*params)
                        self.assertEqual(path.stat().st_size,0x2040+7*512)
                self.assertEqual(len(calls),4)


if __name__=="__main__":
    unittest.main()
