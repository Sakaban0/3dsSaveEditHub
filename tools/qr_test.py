"""Generate a lossless, four-module quiet-zone QR for the offline reader test."""
from pathlib import Path
import struct, zlib
from qrcodegen import QrCode

URL = 'https://example.com/neppuu/module.json'

def matrix(text):
    code = QrCode.encode_text(text, QrCode.Ecc.MEDIUM)
    size = code.get_size()
    return [bytes(0 if code.get_module(x,y) else 255 for x in range(-4,size+4))
            for y in range(-4,size+4)]

def png(text, scale=12):
    rows = matrix(text)
    n = len(rows)*scale
    def chunk(kind, data):
        return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    pixels = b''.join((b'\0'+b''.join(bytes([x])*scale for x in row))*scale for row in rows)
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',n,n,8,0,0,0,0))
            +chunk(b'IDAT',zlib.compress(pixels,9))+chunk(b'IEND',b''))

if __name__ == '__main__':
    (Path(__file__).resolve().parents[1]/'dist/QR-test.png').write_bytes(png(URL))
