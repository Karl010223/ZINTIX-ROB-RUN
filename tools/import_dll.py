#!/usr/bin/env python3
"""Liest eine GameAssembly.dll und traegt die daraus ableitbaren Werte in RobRunSDK.h ein:
ClassTable::Slot (aus der GetClassByIndex-Signatur) sowie kPeTimestamp, kPeSizeOfImage
und kGameAssemblySha256.  Aufruf: import_dll.py <GameAssembly.dll>
"""
import re, sys, struct, hashlib
from pathlib import Path

SDK = Path(__file__).resolve().parent.parent / "ZintixRobRun" / "SDK" / "RobRunSDK.h"
SIG = re.compile(rb"\x48\x63\xC8\x48\x8B\x05(....)\x48\x8B\x04\xC8\xC3", re.S)


def main(dll):
    b = Path(dll).read_bytes()
    lf = struct.unpack_from("<I", b, 0x3C)[0]
    assert b[lf:lf + 4] == b"PE\0\0", "keine PE-Datei"
    nsec = struct.unpack_from("<H", b, lf + 6)[0]
    timestamp = struct.unpack_from("<I", b, lf + 8)[0]
    opt = struct.unpack_from("<H", b, lf + 20)[0]
    image = struct.unpack_from("<I", b, lf + 24 + 56)[0]
    slots = set()
    for i in range(nsec):
        o = lf + 24 + opt + i * 40
        vsize, va, rawsize, raw = struct.unpack_from("<IIII", b, o + 8)
        if not struct.unpack_from("<I", b, o + 36)[0] & 0x20000000:  # nur Code-Sektionen
            continue
        data = b[raw:raw + min(vsize, rawsize)]
        for m in SIG.finditer(data):
            slots.add(va + m.start() + 10 + struct.unpack("<i", m.group(1))[0])
    if len(slots) != 1:
        sys.exit(f"ClassTable-Signatur: {len(slots)} Treffer {sorted(map(hex, slots))} - nichts geaendert")
    slot = slots.pop()

    raw = SDK.read_bytes().decode("utf-8")
    nl = "\r\n" if "\r\n" in raw else "\n"
    t = raw.replace("\r\n", "\n")
    sha = hashlib.sha256(b).hexdigest()
    for pat, new in [
        (r"(ClassTable \{\n(?:.*\n)*?inline constexpr std::uintptr_t Slot = )0x[0-9A-Fa-f]+", f"0x{slot:X}"),
        (r"(kPeTimestamp = )0x[0-9A-Fa-f]+u", f"0x{timestamp:X}u"),
        (r"(kPeSizeOfImage = )0x[0-9A-Fa-f]+u", f"0x{image:X}u"),
        (r'(kGameAssemblySha256 =\n\s*")[0-9a-f]{64}', sha),
    ]:
        t, n = re.subn(pat, lambda m: m.group(1) + new, t, count=1)
        assert n == 1, pat
    SDK.write_bytes(t.replace("\n", nl).encode("utf-8"))
    print(f"ClassTable::Slot=0x{slot:X} PeTimestamp=0x{timestamp:X} SizeOfImage=0x{image:X} sha256={sha[:16]}...")


if __name__ == "__main__":
    main(sys.argv[1])
