"""Exercise the hub installer on ARM with an offline HTTP response and in-memory SD.
Run from SaveEditHub with DEVKITPRO set, Unicorn 2 installed and a built GO2 module.
"""
import os, sys, tempfile, subprocess, zlib, zipfile
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE
from unicorn.arm_const import (UC_ARM_REG_SP, UC_ARM_REG_PC, UC_ARM_REG_LR,
                             UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3)
mod = Path('../SEHmodule_InazumaElevenGO2')
sys.path.insert(0,str(mod/'tools'))
from release import release

setup = r'''
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
#include <errno.h>
#include <sys/stat.h>
typedef uint32_t u32;
typedef uint8_t u8;
enum {ABI=3, ARENA=8*1024*1024,CODE_START=4096};
static bool safeName(const char *s);
static bool deleteTree(char *dir,size_t cap,int level,bool commit){return true;}
#define openNetLog() NULL
#define camStamp(a,b) ((void)0)
#define progressFrame(...) ((void)0)
#define MOCK __attribute__((noinline,noipa))
MOCK u32 crcBytes(const u8 *p,u32 n){return 0;}
MOCK bool fetchUpdate(const char *url,u8 *p,u32 n,u32 *len){return false;}
MOCK FILE *mockOpen(const char *p,const char *m){return NULL;}
MOCK size_t mockWrite(const void *p,size_t size,size_t n,FILE *f){return 0;}
MOCK size_t mockRead(void *p,size_t size,size_t n,FILE *f){return 0;}
MOCK char *mockGets(char *p,int n,FILE *f){return NULL;}
MOCK int mockRename(const char *a,const char *b){return 0;}
MOCK int mockExists(const char *p){return 0;}
static int mockStat(const char *p,struct stat *s){
    if(!mockExists(p)){errno=ENOENT;return -1;}
    s->st_mode=S_IFREG;return 0;
}
#define fopen mockOpen
#define fclose(f) 0
#define fwrite mockWrite
#define fread mockRead
#define fgets mockGets
#define rename mockRename
#define stat(p,s) mockStat(p,s)
#define mkdir(p,m) 0
'''
entry = r'''
const char *run(int mode){
    int index=0;
    if(mode){
        available=2;
        strcpy(library[0].path,MODULE_DIR "/other/other.seh");
        Entry *e=&library[1];
        strcpy(e->path,MODULE_DIR "/IEGO2/IEGO2.seh");
        if(!header(mockOpen(e->path,"rb"),&e->h))return "header";
        if(mode==2)index=1;
    }
    const char *result=checkUpdate(&index,mode==2?NULL:"https://host/module.json");
    if(result)return result;
    if(!up.offer||index!=(mode!=0)||up.fresh!=(mode==0))return "wrong target";
    return installUpdate(up.fresh?NULL:library+index);
}
'''
def build(tmp):
    discovery=Path('source/discovery.inc').read_text().split('static void loadEditors')[0]
    safe=Path('source/module_actions.inc').read_text().split('// Only descend')[0]
    update=Path('source/update.inc').read_text().split('static void drawOffer')[0]
    update=update[update.index('#define UP_LIMIT'):update.index('#include "https.inc"')]+update[update.index('static int verNumber'):]
    src=tmp/'test.c'
    src.write_text(setup+discovery+safe+update+entry)
    base=str(Path(os.environ['DEVKITPRO'])/'devkitARM/bin/arm-none-eabi-')
    elf=tmp/'test.elf'
    raw=tmp/'test.bin'
    env=dict(os.environ,TEMP=str(tmp.resolve()),TMP=str(tmp.resolve()),TMPDIR=str(tmp.resolve()))
    subprocess.run([base+'gcc','-march=armv6k','-mfloat-abi=soft','-O2','-nostartfiles',
                    '-Wl,-e,run','-Wl,-Ttext=0x10000',src,'-lc','-lgcc','-lnosys','-o',elf],check=True,env=env)
    subprocess.run([base+'objcopy','-O','binary',elf,raw],env=env,check=True)
    symbols=subprocess.check_output([base+'nm',elf],env=env,text=True)
    return raw.read_bytes(),{s[2]:int(s[0],16) for row in symbols.splitlines() if len(s:=row.split())==3}
def run(mode,expected,broken=False,rollback=False):
    u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    u.mem_map(0x10000,0x2000000)
    u.mem_write(0x10000,binary)
    root='sdmc:/3ds/SaveEditHub/modules/IEGO2'
    path=root+'/IEGO2.seh'
    old=original[:476]+b'0.1.0'+original[481:]
    fs={path:original if mode==3 else old} if mode else {}
    if mode==2:fs[root+'/update.url']=b'https://host/module.json\n'
    current=''
    def string(p):return bytes(u.mem_read(p,1024)).split(b'\0')[0].decode()
    def hook(cpu,pc,size,name):
        nonlocal current
        a,b,c=[u.reg_read(r) for r in (UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2)]
        value=0
        if name=='crcBytes':value=zlib.crc32(u.mem_read(a,b))
        elif name=='mockExists':value=int(any(k==string(a) or k.startswith(string(a)+'/') for k in fs))
        elif name=='mockOpen':
            current=string(a)
            assert current.startswith("sdmc:/3ds/SaveEditHub/modules/") and ".." not in current.split("/")
            value=int(current in fs or string(b)=='wb')
        elif name=='mockWrite':fs[current]=bytes(u.mem_read(a,b*c));value=c
        elif name=='mockRead':u.mem_write(a,fs[current][:b*c]);value=c
        elif name=='mockGets':u.mem_write(a,fs[current]+b'\0');value=a
        elif name=='mockRename':
            src,dst=string(a),string(b)
            assert all(x.startswith("sdmc:/3ds/SaveEditHub/modules/") for x in (src,dst))
            if rollback and '/.new-' in src:value=1
            else:
                for k in list(fs):
                    if k.startswith(src+'/'):fs[dst+k[len(src):]]=fs.pop(k)
        elif name=='fetchUpdate':
            data=responses[string(a)]
            if broken and string(a).endswith('.zip'):data=data[:-1]+bytes([data[-1]^1])
            assert len(data)<=c
            u.mem_write(b,data)
            u.mem_write(u.reg_read(UC_ARM_REG_R3),len(data).to_bytes(4,'little'))
            value=1
        u.reg_write(UC_ARM_REG_R0,value)
        u.reg_write(UC_ARM_REG_PC,u.reg_read(UC_ARM_REG_LR))
    for name in ('crcBytes','fetchUpdate','mockExists','mockOpen','mockWrite','mockRead','mockGets','mockRename'):
        u.hook_add(UC_HOOK_CODE,hook,name,begin=symbols[name],end=symbols[name])
    u.reg_write(UC_ARM_REG_SP,0x2000000)
    u.reg_write(UC_ARM_REG_LR,0x1f00000)
    u.reg_write(UC_ARM_REG_R0,mode)
    u.emu_start(symbols['run'],0x1f00000,count=30000000)
    assert u.reg_read(UC_ARM_REG_PC)==0x1f00000
    result=string(u.reg_read(UC_ARM_REG_R0))
    assert result==expected,(result,expected)
    assert fs[path]==(old if broken or rollback else original)
    if mode==3:
        print(mode,result);return
    if not broken and not rollback:assert fs[root+'/update.url']==b'https://host/module.json\n'
    print(mode,result)
with tempfile.TemporaryDirectory(dir='tests') as folder:
    tmp=Path(folder)
    release(mod/'dist/IEGO2.zip',tmp,'https://host/module.json','https://host/IEGO2.zip','test')
    responses={'https://host/'+k:(tmp/k).read_bytes() for k in ['module.json','IEGO2.zip']}
    with zipfile.ZipFile(tmp/'IEGO2.zip') as z:original=z.read('IEGO2/IEGO2.seh')
    assert responses['https://host/IEGO2.zip']==(mod/'dist/IEGO2.zip').read_bytes()
    binary,symbols=build(tmp)
    run(0,'installed')
    run(1,'updated')
    run(2,'updated')
    run(3,'latest')
    run(1,'bad_info',broken=True)
    run(1,'update_error',rollback=True)
