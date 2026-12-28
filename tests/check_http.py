"""Offline ARM tests for the HTTP parser using short reads at TLS record boundaries."""
import os, tempfile, subprocess
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM
from unicorn.arm_const import UC_ARM_REG_LR, UC_ARM_REG_R0, UC_ARM_REG_SP, UC_ARM_REG_PC

src=Path('source/https.inc').read_text()
update=Path('source/update.inc').read_text()
setup=r'''
#include <stdlib.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <ctype.h>
typedef uint32_t u32;
typedef uint8_t u8;
typedef struct {
    char line[4096],redirect[4096],url[4096];
    unsigned char buf[4096];
    int pos,end,io,err;
    const char *stage;
    u32 received;
    bool canceled;
} Network;
#define netLog(...) ((void)0)
#define progressFrame(...) ((void)0)
#define musicUpdate() ((void)0)
#define hidScanInput() ((void)0)
#define hidKeysDown() 0
#define KEY_B 2
static const char *cursor;
static int br_sslio_read(int *io,void *p,size_t n){
    size_t left=strlen(cursor);
    if(n>left)n=left;
    if(n>7)n=7;
    memcpy(p,cursor,n);cursor+=n;return (int)n;
}
'''
code=setup+update[update.index('static bool httpsUrl'):update.index('#include "https.inc"')]
code+=src[src.index('static bool netLine'):src.index('static bool netRequest')]
code+='static bool response(Network *n,u8 *out,u32 capacity){ size_t hn=4;\n'
code+=src[src.index('    n->stage="Header"'):src.index('static FILE *openNetLog')]
code+=r'''
int run(void){
    Network state={0};
    u8 out[32]={0};
    strcpy(state.url,"https://host/a");
    cursor="HTTP/1.1 302 Found\r\nLocation: /new\r\n\r\n";
    if(!response(&state,out,32)||strcmp(state.url,"https://host/new"))return 1;
    state.pos=state.end=0;
    cursor="HTTP/1.1 302 Found\r\nLocation: https://example.org/zip?q=1\r\n\r\n";
    if(!response(&state,out,32)||strcmp(state.url,"https://example.org/zip?q=1"))return 2;
    state.pos=state.end=0;
    cursor="HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\n0123456789";
    if(!response(&state,out,32)||state.received!=10||memcmp(out,"0123456789",10))return 3;
    state.pos=state.end=state.received=0;
    cursor="HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n4\r\n1234\r\n6\r\n567890\r\n0\r\n\r\n";
    if(!response(&state,out,32)||state.received!=10||memcmp(out,"1234567890",10))return 4;
    state.pos=state.end=state.received=0;
    cursor="HTTP/1.1 200 OK\r\nContent-Length: 123\r\n\r\n";
    if(response(&state,out,32))return 5;
    state.pos=state.end=0;
    cursor="HTTP/1.1 302 Found\r\nLocation: http://host/zip\r\n\r\n";
    if(response(&state,out,32))return 6;
    return 0;
}
'''
with tempfile.TemporaryDirectory(dir='tests') as folder:
    tmp=Path(folder)
    base=str(Path(os.environ['DEVKITPRO'])/'devkitARM/bin/arm-none-eabi-')
    c=tmp/'test.c';c.write_text(code)
    elf=tmp/'test.elf';raw=tmp/'test.bin'
    env=dict(os.environ,TEMP=str(tmp.resolve()),TMP=str(tmp.resolve()),TMPDIR=str(tmp.resolve()))
    subprocess.run([base+'gcc','-march=armv6k','-mfloat-abi=soft','-O2','-nostartfiles',
                    '-Wl,-e,run','-Wl,-Ttext=0x10000',c,'-lc','-lgcc','-lnosys','-o',elf],check=True,env=env)
    subprocess.run([base+'objcopy','-O','binary',elf,raw],check=True,env=env)
    symbols=subprocess.check_output([base+'nm',elf],env=env,text=True)
    entry=next(int(s.split()[0],16) for s in symbols.splitlines() if s.endswith(' T run'))
    u=Uc(UC_ARCH_ARM,UC_MODE_ARM)
    u.mem_map(0x10000,0x400000);u.mem_write(0x10000,raw.read_bytes())
    u.reg_write(UC_ARM_REG_SP,0x400000);u.reg_write(UC_ARM_REG_LR,0x300000)
    u.emu_start(entry,0x300000,count=3000000)
    assert u.reg_read(UC_ARM_REG_PC)==0x300000
    assert u.reg_read(UC_ARM_REG_R0)==0,u.reg_read(UC_ARM_REG_R0)
    print("HTTP tests passed")
