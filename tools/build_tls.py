"""Offline cross-build of the vendored BearSSL TLS client for ARM11."""
import concurrent.futures as futures
import hashlib, os, subprocess, sys, tarfile, tempfile
from pathlib import Path

ROOT=Path(__file__).resolve().parents[1]
SHA='6705bba1714961b41a728dfc5debbe348d2966c117649392f8c8139efc83ff14'

def build(gcc):
    source=ROOT/'vendor/bearssl-0.6.tar.gz'
    if hashlib.sha256(source.read_bytes()).hexdigest()!=SHA:
        raise ValueError('Unexpected BearSSL archive')
    out=ROOT/'build-tools/tls'
    out.mkdir(parents=True,exist_ok=True)
    lib=out/'libbearssl.a'
    if lib.exists() and lib.stat().st_mtime>max(Path(__file__).stat().st_mtime,source.stat().st_mtime) and (out/'bearssl.h').exists():
        return out
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        base=Path(tmp)
        with tarfile.open(source) as archive:
            for member in archive:
                name=Path(member.name)
                if not member.isfile() or name.parts[1] not in ('inc','src') or name.suffix not in ('.h','.c'):continue
                path=base.joinpath(*name.parts[1:])
                path.parent.mkdir(exist_ok=True,parents=True)
                path.write_bytes(archive.extractfile(member).read())
        env=dict(os.environ,TMP=tmp,TEMP=tmp,TMPDIR=tmp)
        def compile_one(item):
            i,file=item
            subprocess.run([gcc,'-march=armv6k','-mtune=mpcore','-mfloat-abi=hard','-mtp=soft',
                '-Os','-std=gnu11','-ffunction-sections','-fdata-sections',
                '-DBR_NO_ARITH_SHIFT=0','-DBR_USE_URANDOM=0','-DBR_USE_GETENTROPY=0',
                '-DBR_USE_UNIX_TIME=0','-Iinc','-Isrc','-c',file.relative_to(base),'-o',str(i)+'.o'],
                env=env,cwd=base,check=True)
        with futures.ThreadPoolExecutor(6) as pool:
            list(pool.map(compile_one,enumerate(sorted((base/'src').rglob('*.c')))))
        ar=Path(gcc).with_name(Path(gcc).name.replace('gcc','ar'))
        subprocess.run([ar,'rcs',lib.name,*sorted(p.name for p in base.glob('*.o'))],cwd=base,env=env,check=True)
        for p in (base/'inc').glob('*.h'):p.replace(out/p.name)
        (base/lib.name).replace(lib)
    return out

# Extract the public subject and key of each Mozilla trust anchor at build time.
def fields(data):
    pos=0
    while pos<len(data):
        start=pos
        tag,n=data[pos:pos+2];pos+=2
        if n&128:
            k=n&127
            if not 1<=k<=4:raise ValueError('Invalid DER length')
            n=int.from_bytes(data[pos:pos+k],'big');pos+=k
        if pos+n>len(data):raise ValueError('Truncated DER')
        yield tag,data[pos:pos+n],data[start:pos+n]
        pos+=n

def anchors(out):
    import re,base64
    def blob(b):
        return '(unsigned char*)"'+''.join('\\x%02x'%x for x in b)+'",'+str(len(b))
    def seq(b):
        return list(fields(next(fields(b))[1]))
    roots=[]
    pem=(ROOT/'vendor/cacert.pem').read_text('utf8')
    for raw in re.findall('BEGIN CERTIFICATE-----([^-]+)-----END CERTIFICATE',pem):
        tbs=list(fields(seq(base64.b64decode(raw))[0][1]))
        if tbs[0][0]==160:tbs.pop(0)
        dn=tbs[4][2]
        algo,bits=fields(tbs[5][1])
        oid=list(fields(algo[1]))
        key=bits[1][1:]
        if oid[0][1].hex()=='2a864886f70d010101':
            m,e=seq(key)
            pub='BR_KEYTYPE_RSA,{.rsa={'+blob(m[1].lstrip(b'\0'))+','+blob(e[1])+'}}'
        elif oid[0][1].hex()=='2a8648ce3d0201':
            curve={'2a8648ce3d030107':23,'2b81040022':24,'2b81040023':25}[oid[1][1].hex()]
            pub='BR_KEYTYPE_EC,{.ec={'+str(curve)+','+blob(key)+'}}'
        else:raise ValueError('Unknown CA public key algorithm')
        roots.append('{{'+blob(dn)+'},BR_X509_TA_CA,{'+pub+'}},')
    if len(roots)<80:raise ValueError('Incomplete root bundle')
    (out/'trust.inc').write_text('\n'.join(roots),'ascii')

if __name__=='__main__':anchors(build(Path(sys.argv[1]).resolve()))
