# Zintix Web-Menü (Cloudflare Worker)

Web-Oberfläche zum Steuern der Cheat-Settings vom PC oder Handy.
Hält Config + Profile in KV, abgesichert über einen geheimen Token.

## Deploy — Variante A: Dashboard (keine CLI, ~3 Klicks)

1. **KV anlegen:** Cloudflare-Dashboard → *Storage & Databases → KV →
   Create namespace*, Name z. B. `zintix`.
2. **Worker anlegen:** *Workers & Pages → Create → Worker*, Name `zintix`
   → *Deploy* → *Edit code*. Den gesamten Inhalt von `src/index.js`
   einfügen und *Deploy*.
3. **Bindings setzen:** Worker → *Settings → Variables & Bindings*:
   - **KV namespace binding:** Variable `ZINTIX_KV` → den KV von Schritt 1.
   - **Secret (Text):** `ZINTIX_TOKEN` → ein selbst gewähltes Passwort.
   *Deploy*.

Fertig: `https://zintix.<dein-subdomain>.workers.dev` öffnen, Token
eingeben. Denselben Token später im Cheat (DMA-Tab) eintragen.

## Deploy — Variante B: Wrangler (CLI)

```
npm i -g wrangler
wrangler login
wrangler kv namespace create ZINTIX_KV   # id in wrangler.toml eintragen
wrangler secret put ZINTIX_TOKEN         # Token eingeben
wrangler deploy
```

## API (für den Cheat-Poller)

- `GET /api/config`  (Header `X-Token`) → `{ rev, data, updatedBy }`
- `PUT /api/config`  Body `{ data, by }` → speichert, erhöht `rev`
- `GET /api/profiles` → `{ profiles: [...] }`
- `PUT /api/profiles/<name>` Body `{ data }` → Profil speichern
- `GET /api/profiles/<name>` → `{ data }`
- `DELETE /api/profiles/<name>`

Der Cheat pollt `GET /api/config`; steigt `rev`, werden die Felder in
`data` übernommen. Bei lokaler Änderung pusht der Cheat per `PUT`.
