"""ARM test entry built from qr_arm.c and source/quirc. Requires Unicorn and Pillow."""
from pathlib import Path
import sys,io,subprocess,os,tempfile
from PIL import Image, ImageOps
from unicorn import Uc,UC_ARCH_ARM,UC_MODE_ARM
from unicorn.arm_const import UC_ARM_REG_SP,UC_ARM_REG_LR,UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3,UC_ARM_REG_PC
sys.path.insert(0,'tools')
from qr_test import URL,png
def check(src,w,h,result,expected=None):
    frame=Image.new('L',(w,h),220)
    if src:
        size=h*9//10
        tile=src.resize((size,size),Image.Resampling.BILINEAR)
        frame.paste(tile,((w-size)//2,(h-size)//2))
    data=bytearray()
    for g in frame.tobytes():
        data.extend((((g>>3)<<11)|((g>>2)<<5)|(g>>3)).to_bytes(2,'little'))
    u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    from unicorn.arm_const import UC_ARM_REG_C1_C0_2,UC_ARM_REG_FPEXC
    u.reg_write(UC_ARM_REG_C1_C0_2,0xf00000)
    u.reg_write(UC_ARM_REG_FPEXC,0x40000000)
    u.mem_map(0x10000,0x400000)
    u.mem_write(0x10000,binary)
    u.mem_write(0x200000,bytes(data))
    for r,v in [(UC_ARM_REG_SP,0x400000),(UC_ARM_REG_LR,0x300000),(UC_ARM_REG_R0,0x200000),
                (UC_ARM_REG_R1,w),(UC_ARM_REG_R2,h),(UC_ARM_REG_R3,0x310000)]:
        u.reg_write(r,v)
    u.emu_start(entry,0x300000,count=60000000)
    assert u.reg_read(UC_ARM_REG_PC)==0x300000,hex(u.reg_read(UC_ARM_REG_PC))
    status=u.reg_read(UC_ARM_REG_R0)
    text=bytes(u.mem_read(0x310000,1024)).split(b'\0')[0].decode()
    print(w,h,status,text)
    assert status==result and text==(expected or '')
if __name__=='__main__':
    prefix=str(Path(os.environ['DEVKITPRO'])/'devkitARM/bin/arm-none-eabi-')
    with tempfile.TemporaryDirectory(dir='tests') as tmp:
        env=dict(os.environ,TEMP=str(Path(tmp).resolve()),TMP=str(Path(tmp).resolve()),TMPDIR=str(Path(tmp).resolve()))
        elf=Path(tmp)/'qr.elf'
        raw=elf.with_suffix('.bin')
        subprocess.run([prefix+'gcc','-march=armv6k','-mfloat-abi=hard','-mfpu=vfp','-O2',
                        '-nostartfiles','-Wl,-e,test_frame','-Wl,-Ttext=0x10000','tests/qr_arm.c',
                        *sorted(Path('source/quirc').glob('*.c')),'-lm','-lc','-lgcc','-lnosys','-o',elf],env=env,check=True)
        subprocess.run([prefix+'objcopy','-O','binary',elf,raw],env=env,check=True)
        binary=raw.read_bytes()
        symbols=subprocess.check_output([prefix+'nm',elf],env=env,text=True)
        entry=next(int(row.split()[0],16) for row in symbols.splitlines() if row.endswith(' T test_frame'))
    src=Image.open('dist/QR-test.png')
    for w,h in [(400,240),(320,240),(160,120)]:check(src,w,h,1,URL)
    check(src.rotate(90),400,240,1,URL)
    check(ImageOps.mirror(src),400,240,1,URL)
    check(Image.open(io.BytesIO(png('hello'))),400,240,2)
    check(Image.open(io.BytesIO(png('https:///'))),400,240,2)
    check(None,400,240,0)
