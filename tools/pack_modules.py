"""Build optional SD packages. Requires only Python 3.9+ and this source tree."""
import json
from pathlib import Path
import re
import struct
import tempfile
import zipfile
import zlib

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / "source"
PATCHES = [(0x2ab,6),(0x2b5,6),(0x2d2,1),(0x2df,9),(0x2e9,1),(0x242b4,768)]


def rows(section, count):
    result = []
    for line in section.splitlines():
        if not line.startswith("    {"):
            continue
        row = re.sub(r"(0x[\da-fA-F]+|\d+)u(?=,|})", lambda x: str(int(x[1],0)), line.strip().rstrip(","))
        result.append(json.loads(row.replace("{","[").replace("}","]")))
    if len(result) != count:
        raise ValueError(f"Expected {count} rows, got {len(result)}")
    return result


def field(value, width):
    raw = value.encode("utf-8")
    if not raw or len(raw)>=width or b"\0" in raw:
        raise ValueError(value)
    return raw


def neppuu():
    src = SOURCE / "neppuu"
    text = (src / "catalog.inc").read_text("utf-8-sig")
    names = rows((src/"names.h").read_text("utf-8-sig"),1578)
    sections = text.split("static ")[1:5]
    records,items,moves,defs = [rows(s,n) for s,n in zip(sections,(73,2906,302,1578))]
    labels = ROOT/"assets/neppuu-names.json"
    jp,inventory = json.loads(labels.read_text("utf-8")) if labels.exists() else ({},{})
    names = [(key,jp.get(f"{key:08X}",name)) for key,name in names]
    items = [(key,inventory.get(f"{key:08X}",name),cat) for key,name,cat in items]
    body = bytearray()
    for key,name in names:
        body += struct.pack("<I72s",key,field(name,72))
    for name,pos,mask in records:
        body += struct.pack("<40sII",field(name,40),pos,mask)
    for key,name,cat in items+moves:
        body += struct.pack("<I48sI",key,field(name,48),cat)
    for label,points,ids in defs:
        body += struct.pack("<16sI4I",field(label,16),points,*ids)
    patches = re.findall(r"memcpy\(data\+(0x\w+),\(byte\[\]\){([^}]+)},(\d+)\);",text)
    if [(int(p,16),int(n)) for p,_,n in patches] != PATCHES:
        raise ValueError("Unexpected unlock ranges")
    for _,values,n in patches:
        patch = bytes(int(v,16) for v in values.split(","))
        if len(patch)!=int(n):
            raise ValueError("Patch length")
        body += patch
    banner = (SOURCE/"banner.bin").read_bytes()
    if len(banner)!=131072:
        raise ValueError("Banner size")
    body += banner
    return struct.pack("<8sIII",b"SHNEPPUU",1,len(body),zlib.crc32(body))+body


def read_labels(raw):
    labels={}
    widths={"player":72,"item":48,"move":48,"record":40}
    for line in raw.decode("utf-8-sig").splitlines():
        if not line or line.startswith("#"):
            continue
        key,sep,value=line.partition("=")
        if not key or not sep or key in labels or len(line.encode())>248:
            raise ValueError(f"Invalid or duplicate label: {key}")
        width=144
        if "." in key:
            kind,ident=key.split(".",1)
            if kind not in widths or not re.fullmatch("[0-9A-F]{8}",ident):
                raise ValueError(f"Unknown name key: {key}")
            width=widths[kind]
        if not value.strip() or len(value.encode())>=width or "\0" in value:
            raise ValueError(f"{key}: expected 1 to {width-1} UTF-8 bytes")
        labels[key]=value
    return labels


def package(out):
    out.mkdir(parents=True, exist_ok=True)
    name="SaveEditHub-Neppuu.zip"
    path="3ds/SaveHub/modules/"
    payloads={path+"neppuu.shm":neppuu()}
    expected=None
    for lang in ("ja.ini","en.ini"):
        raw=(SOURCE/"neppuu/lang"/lang).read_bytes()
        keys=set(read_labels(raw))
        if not keys or (expected is not None and keys!=expected):
            raise ValueError(f"Label keys differ: {lang} {sorted(keys^(expected or set()))[:5]}")
        expected=keys
        payloads[path+"neppuu/lang/"+lang]=raw
    icons=ROOT/"assets/neppuu-icons.bin"
    if icons.is_file():
        payloads[path+"neppuu/icons.bin"]=icons.read_bytes()
    pictures=ROOT/"assets/neppuu.shp"
    if pictures.is_file():
        payloads[path+"neppuu.shp"]=pictures.read_bytes()
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        dst=Path(tmp)/name
        with zipfile.ZipFile(dst,"w",zipfile.ZIP_DEFLATED) as archive:
            for entry,raw in payloads.items():
                archive.writestr(entry,raw)
        with zipfile.ZipFile(dst) as archive:
            for entry,raw in payloads.items():
                if archive.read(entry)!=raw:
                    raise ValueError(entry)
        dst.replace(out/name)
        print(f"{name}  ->  {path}")


if __name__=="__main__":
    package(ROOT/"dist")
