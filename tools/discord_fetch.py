#!/usr/bin/env python3
"""Holt neue .h/.txt-Anhaenge aus einem Discord-Kanal nach offsets/inbox/.

Env: DISCORD_BOT_TOKEN, DISCORD_OFFSETS_CHANNEL_ID (DISCORD_API nur fuer Tests).
Merkt sich die letzte Nachricht in offsets/.discord_last_id.  Beim ersten Lauf wird nur
die neueste Nachricht als Ausgangspunkt gemerkt, alter Kanalverlauf wird nicht importiert.
"""
import json, os, re, sys, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
INBOX = ROOT / "offsets" / "inbox"
STATE = ROOT / "offsets" / ".discord_last_id"
API = os.environ.get("DISCORD_API", "https://discord.com/api/v10")
MAX_BYTES = 5 * 1024 * 1024


def get(url, token=None):
    req = urllib.request.Request(url, headers={"User-Agent": "zintix-offsets (github-actions)"})
    if token: req.add_header("Authorization", "Bot " + token)
    with urllib.request.urlopen(req, timeout=30) as r:
        return r.read()


def main():
    token, chan = os.environ["DISCORD_BOT_TOKEN"], os.environ["DISCORD_OFFSETS_CHANNEL_ID"]
    last = STATE.read_text().strip() if STATE.exists() else ""
    url = f"{API}/channels/{chan}/messages?limit=" + (f"50&after={last}" if last else "1")
    msgs = sorted(json.loads(get(url, token)), key=lambda m: int(m["id"]))
    if not last:
        if msgs: STATE.write_text(msgs[-1]["id"])
        print("Erster Lauf: Ausgangspunkt gemerkt, nichts importiert."); return
    got = 0
    for m in msgs:
        for a in m.get("attachments", []):
            name = re.sub(r"[^\w.\-]", "_", a["filename"])
            if not name.lower().endswith((".h", ".txt")) or a.get("size", 0) > MAX_BYTES:
                print("uebersprungen:", a["filename"]); continue
            INBOX.mkdir(parents=True, exist_ok=True)
            (INBOX / f"{m['id']}-{name}").write_bytes(get(a["url"]))
            got += 1; print("geladen:", name)
    if msgs: STATE.write_text(msgs[-1]["id"])
    print(f"{got} Datei(en) geladen.")


if __name__ == "__main__":
    main()
