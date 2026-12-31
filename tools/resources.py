"""Packs the icon, manifest and version into a Windows resource file: resources.py NATIVE_DIR OUT.res"""
import pathlib, struct, sys

VERSION = (0, 1, 0, 0)
INFO = {"CompanyName": "Anas Nafees", "LegalCopyright": "Copyright (c) 2026 Anas Nafees. MIT License.", "Comments": "https://www.anasnafees.com/", "FileDescription": "Blood File Explorer", "ProductName": "Blood File Explorer", "FileVersion": "0.1.0", "ProductVersion": "0.1.0", "OriginalFilename": "Blood File Explorer.exe"}
ICON, GROUP, VERSIONINFO, MANIFEST = 3, 14, 16, 24

pad = lambda b: b + b"\0" * (-len(b) % 4)

def resource(kind, name, data):
    head = struct.pack("<HHHHIHHII", 0xFFFF, kind, 0xFFFF, name, 0, 0x1030, 0x409, 0, 0)
    return pad(struct.pack("<II", len(data), 8 + len(head)) + head + data)

def block(key, value=b"", text=False, children=()):
    body = pad(b"\0" * 6 + key.encode("utf-16le") + b"\0\0") + value
    for c in children: body = pad(body) + c
    return struct.pack("<HHH", len(body), len(value) // 2 if text else len(value), int(text)) + body[6:]

def version():
    hi, lo = VERSION[0] << 16 | VERSION[1], VERSION[2] << 16 | VERSION[3]
    fixed = struct.pack("<13I", 0xFEEF04BD, 0x10000, hi, lo, hi, lo, 0x3F, 0, 0x40004, 1, 0, 0, 0)
    strings = [block(k, v.encode("utf-16le") + b"\0\0", True) for k, v in INFO.items()]
    return block("VS_VERSION_INFO", fixed, children=[block("StringFileInfo", text=True, children=[block("040904B0", text=True, children=strings)]),
                                                     block("VarFileInfo", text=True, children=[block("Translation", struct.pack("<HH", 0x409, 1200))])])

native, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
ico = (native / "app.ico").read_bytes()
group = ico[:6]
res = struct.pack("<IIHHHHIHHII", 0, 32, 0xFFFF, 0, 0xFFFF, 0, 0, 0, 0, 0, 0)
for i in range(struct.unpack_from("<H", ico, 4)[0]):
    entry = ico[6 + 16 * i:22 + 16 * i]
    size, at = struct.unpack_from("<II", entry, 8)
    res += resource(ICON, i + 1, ico[at:at + size])
    group += entry[:12] + struct.pack("<H", i + 1)
res += resource(GROUP, 1, group) + resource(MANIFEST, 1, (native / "app.manifest").read_bytes()) + resource(VERSIONINFO, 1, version())
out.write_bytes(res)
