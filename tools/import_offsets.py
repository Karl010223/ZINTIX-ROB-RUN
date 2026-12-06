#!/usr/bin/env python3
"""Baut neue Offset-Dateien aus offsets/inbox/ in ZintixRobRun/SDK/RobRunSDK.h ein.

Formate (automatisch erkannt):
  * ketamine-Export (.h mit kEntries): "Klasse.Feld" -> Wert.  Vorhandene Felder
    werden aktualisiert, neue Felder im selben Namespace angehaengt.
  * Textexport mit [TypeInfo Globals]: nur die unten in INI_MAP genannten Schluessel.
Verarbeitete Dateien wandern nach offsets/applied/.  Exit 1 bei unbekanntem Format.
"""
import re, sys, shutil
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SDK = ROOT / "ZintixRobRun" / "SDK" / "RobRunSDK.h"
INBOX = ROOT / "offsets" / "inbox"
APPLIED = ROOT / "offsets" / "applied"

ALIAS = {"DoorStateModel": "DoorStateModelOffset", "WorldEntitiesModel": "WorldEntitiesModelFields"}
INI_MAP = {  # Schluessel im Textexport -> (Namespace, Konstante)
    "battle_model_ti": ("TypeInfo", "BattleModel"),
    "updater_ti": ("TypeInfo", "BattleEntitiesUpdater"),
}
TAG = "// ketamine.cc (automatisch importiert)"


def norm(n): return n.lstrip("_").lower()


def pas(f):
    if f == "k__BackingField": return "BackingField"
    f = f.lstrip("_")
    return f[:1].upper() + f[1:]


def ns_span(text, ns):
    m = re.search(r"namespace %s \{\n" % re.escape(ns), text)
    if not m: return None
    end = text.index("\n}", m.end())
    return m.end(), end


def set_value(text, ns, name, value, log):
    """Liefert (neuer Text, Aenderung?).  Fuegt das Feld an, wenn es fehlt."""
    span = ns_span(text, ns)
    if not span:
        log.append(f"  uebersprungen (Namespace {ns} fehlt): {name}")
        return text, False
    a, b = span
    block = text[a:b]
    for m in re.finditer(r"(inline constexpr std::uintptr_t\s+(\w+)\s*=\s*)(0x[0-9A-Fa-f]+)", block):
        if norm(m.group(2)) == norm(name):
            if int(m.group(3), 16) == value: return text, False
            log.append(f"  {ns}::{m.group(2)}: {m.group(3)} -> 0x{value:X}")
            new = block[:m.start(3)] + f"0x{value:X}" + block[m.end(3):]
            return text[:a] + new + text[b:], True
    log.append(f"  neu {ns}::{name} = 0x{value:X}")
    line = f"\ninline constexpr std::uintptr_t {name} = 0x{value:X}; {TAG}"
    return text[:b] + line + text[b:], True


def apply_ketamine(src, text, log):
    ents = re.findall(r'\{"(\w+)", "([^"]+)", "([^"]+)"\}', src)
    nums = [(n, int(v, 16)) for _, n, v in ents if v.startswith("0x")]
    if len(nums) < 50: raise SystemExit("ketamine-Datei: zu wenige Eintraege (%d)" % len(nums))
    changed = 0
    for n, v in nums:
        cls, field = n.split(".", 1)
        text, c = set_value(text, ALIAS.get(cls, cls), pas(field), v, log)
        changed += c
    return text, changed


def apply_ini(src, text, log):
    changed = 0
    sec = ""
    for line in src.splitlines():
        s = line.strip()
        if s.startswith("["): sec = s; continue
        m = re.match(r"(\w+)\s*=\s*(0x[0-9A-Fa-f]+)", s)
        if m and m.group(1) in INI_MAP:
            ns, name = INI_MAP[m.group(1)]
            text, c = set_value(text, ns, name, int(m.group(2), 16), log)
            changed += c
    return text, changed


def main():
    files = sorted(p for p in INBOX.iterdir() if p.is_file() and p.name != "README.md")
    if not files:
        print("Nichts in offsets/inbox/."); return 0
    raw = SDK.read_bytes().decode("utf-8")
    nl = "\r\n" if "\r\n" in raw else "\n"
    text = raw.replace("\r\n", "\n")
    total = 0
    for f in files:
        src = f.read_text(encoding="utf-8", errors="replace")
        log = []
        if "kEntries" in src: text, c = apply_ketamine(src, text, log)
        elif "[TypeInfo Globals" in src: text, c = apply_ini(src, text, log)
        else:
            print(f"{f.name}: unbekanntes Format"); return 1
        print(f"{f.name}: {c} Aenderungen"); print("\n".join(log))
        total += c
        APPLIED.mkdir(exist_ok=True); shutil.move(str(f), APPLIED / f.name)
    SDK.write_bytes(text.replace("\n", nl).encode("utf-8"))
    print(f"Gesamt: {total} Aenderungen")
    return 0


if __name__ == "__main__":
    sys.exit(main())
