// Zintix Web-Menü — Cloudflare Worker
// Zugang über Lizenzschlüssel (read-only gegen die Lizenz-D1, ohne Geräte-
// Bindung) oder den Admin-Token. Config + Profile liegen pro Lizenz getrennt
// in KV. Der Cheat pollt GET /api/config; die Weboberfläche schreibt per PUT.
//
// Bindings:
//   KV     ZINTIX_KV
//   D1     LICENSE_DB   (zintix-licenses, read-only)
//   Secret ZINTIX_TOKEN (Admin-Zugang, optional)

const DEFAULT_CONFIG = {
  esp: true, box: true, skeleton: true, name: true, distance: true,
  weapon: true, health: true, textGlow: true, skeletonGlow: true,
  cleanColors: true, enemyCounter: false, offscreenArrows: false,
  maxDistance: 1000,
  aim: true, silent: true, fov: 14, smooth: 5,
  accent: "#7c5cff"
};

const enc = new TextEncoder();
const hex = (buf) => [...new Uint8Array(buf)].map((b) => b.toString(16).padStart(2, "0")).join("");
async function sha256Hex(str) { return hex(await crypto.subtle.digest("SHA-256", enc.encode(str))); }
const normalizeKey = (k) => (k || "").replace(/\s+/g, "").toUpperCase();
const nowS = () => Math.floor(Date.now() / 1000);

function cors(h = {}) {
  return Object.assign({
    "access-control-allow-origin": "*",
    "access-control-allow-headers": "content-type,x-token",
    "access-control-allow-methods": "GET,PUT,POST,DELETE,OPTIONS"
  }, h);
}
function json(obj, status = 200) {
  return new Response(JSON.stringify(obj), { status, headers: cors({ "content-type": "application/json" }) });
}

// Prüft den mitgeschickten Schlüssel. Admin-Token -> gemeinsamer "admin"-
// Namespace. Sonst Lizenzschlüssel -> eigener Namespace (= Key-Hash).
// Rückgabe: { ns, expires } oder null (ungültig).
async function auth(req, env) {
  const u = new URL(req.url);
  const t = req.headers.get("x-token") || u.searchParams.get("token") || "";
  if (!t) return null;
  if (env.ZINTIX_TOKEN && t === env.ZINTIX_TOKEN) return { ns: "admin", expires: null, admin: true };
  if (!env.LICENSE_DB) return null;
  let row = null;
  try {
    const hash = await sha256Hex(normalizeKey(t));
    row = await env.LICENSE_DB.prepare("SELECT hash,expires,disabled FROM licenses WHERE hash=?").bind(hash).first();
    if (!row || row.disabled || row.expires <= nowS()) return null;
    return { ns: hash, expires: row.expires };
  } catch (e) { return null; }
}

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    if (req.method === "OPTIONS") return json({});

    if (url.pathname === "/" || url.pathname === "") {
      return new Response(HTML, { headers: { "content-type": "text/html;charset=utf-8" } });
    }

    if (url.pathname.startsWith("/api/")) {
      const a = await auth(req, env);
      if (!a) return json({ error: "unauthorized" }, 401);
      const kv = env.ZINTIX_KV;
      const cfgKey = "config:" + a.ns;
      const profPrefix = "profile:" + a.ns + ":";

      if (url.pathname === "/api/config" && req.method === "GET") {
        const raw = await kv.get(cfgKey);
        const base = raw ? JSON.parse(raw) : { rev: 0, data: DEFAULT_CONFIG, updatedBy: "default" };
        base.license = { expires: a.expires, admin: !!a.admin };
        return json(base);
      }
      if (url.pathname === "/api/config" && req.method === "PUT") {
        const body = await req.json().catch(() => ({}));
        const raw = await kv.get(cfgKey);
        const prev = raw ? JSON.parse(raw) : { rev: 0 };
        const cfg = {
          rev: (prev.rev || 0) + 1,
          data: Object.assign({}, DEFAULT_CONFIG, body.data || body || {}),
          updatedBy: body.by || "web",
          ts: Date.now()
        };
        await kv.put(cfgKey, JSON.stringify(cfg));
        cfg.license = { expires: a.expires, admin: !!a.admin };
        return json(cfg);
      }

      if (url.pathname === "/api/profiles" && req.method === "GET") {
        const list = await kv.list({ prefix: profPrefix });
        return json({ profiles: list.keys.map(k => k.name.slice(profPrefix.length)) });
      }
      const pm = url.pathname.match(/^\/api\/profiles\/(.+)$/);
      if (pm) {
        const name = decodeURIComponent(pm[1]).slice(0, 48);
        if (req.method === "PUT") {
          const body = await req.json().catch(() => ({}));
          await kv.put(profPrefix + name, JSON.stringify(Object.assign({}, DEFAULT_CONFIG, body.data || body || {})));
          return json({ ok: true });
        }
        if (req.method === "GET") {
          const raw = await kv.get(profPrefix + name);
          return json({ data: raw ? JSON.parse(raw) : null });
        }
        if (req.method === "DELETE") {
          await kv.delete(profPrefix + name);
          return json({ ok: true });
        }
      }
      return json({ error: "not found" }, 404);
    }

    return new Response("Not found", { status: 404, headers: cors() });
  }
};

const HTML = `<!DOCTYPE html>
<html lang="de">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1, maximum-scale=1">
<meta name="theme-color" content="#060b16">
<title>Zintix</title>
<link rel="preconnect" href="https://fonts.googleapis.com">
<link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600;700;800;900&display=swap" rel="stylesheet">
<style>
  :root{ --acc:#7c5cff; --acc2:#9d7bff; --bg:#060b16; --card:#0e1a2c; --card2:#0a1322; --bd:#1b2a44; --tx:#cdd9ec; --tx2:#7487a2; }
  *{box-sizing:border-box; -webkit-tap-highlight-color:transparent}
  html,body{margin:0}
  body{background:var(--bg);color:var(--tx);font-family:'Inter',system-ui,sans-serif;min-height:100vh;overflow-x:hidden;position:relative}
  body::before{content:"";position:fixed;inset:-30% -30% auto -30%;height:70vh;z-index:0;pointer-events:none;
    background:radial-gradient(60% 60% at 30% 0%,color-mix(in srgb,var(--acc) 30%,transparent) 0%,transparent 70%),
               radial-gradient(50% 50% at 90% 10%,color-mix(in srgb,var(--acc2) 22%,transparent) 0%,transparent 70%);
    filter:blur(10px);animation:drift 14s ease-in-out infinite alternate}
  @keyframes drift{from{transform:translate3d(-2%,0,0) scale(1)}to{transform:translate3d(4%,2%,0) scale(1.08)}}
  .wrap{max-width:720px;margin:0 auto;padding:22px 16px 70px;position:relative;z-index:1}

  /* GATE */
  .gate{max-width:380px;margin:14vh auto;text-align:center;animation:rise .5s ease}
  .gate .badge{margin:0 auto 4px}
  .gate h1{font-size:23px;margin:16px 0 6px;font-weight:800;letter-spacing:.3px;color:#eef4fe}
  .gate p{color:var(--tx2);font-size:13px;margin:0 0 20px}
  .gate .field{position:relative}
  .gate input{width:100%;background:var(--card2);border:1px solid var(--bd);color:#fff;border-radius:12px;
    padding:14px 15px;font-size:15px;letter-spacing:1px;text-align:center;font-weight:600;outline:none;transition:.2s}
  .gate input:focus{border-color:var(--acc);box-shadow:0 0 0 4px color-mix(in srgb,var(--acc) 22%,transparent)}
  .gate button{margin-top:12px;width:100%;border:none;border-radius:12px;padding:14px;font-weight:800;font-size:15px;cursor:pointer;
    color:#0a1020;background:linear-gradient(135deg,var(--acc),var(--acc2));box-shadow:0 10px 30px -10px var(--acc);transition:.15s}
  .gate button:active{transform:translateY(1px)}
  .gerr{color:#ff8f8f;font-size:12.5px;margin-top:12px;min-height:16px}

  /* HEADER */
  .top{display:flex;align-items:center;gap:13px;padding:2px 2px 18px;animation:rise .5s ease}
  .badge{width:44px;height:44px;border-radius:13px;background:linear-gradient(135deg,var(--acc),var(--acc2));
    display:flex;align-items:center;justify-content:center;font-weight:900;color:#0a1020;font-size:18px;
    box-shadow:0 10px 26px -8px var(--acc);flex:none}
  .brand{font-weight:900;letter-spacing:.6px;font-size:21px;color:#eff5ff;line-height:1}
  .tag{font-size:10.5px;color:var(--acc2);font-weight:800;letter-spacing:3px;margin-top:3px}
  .hgap{margin-left:auto;display:flex;flex-direction:column;align-items:flex-end;gap:5px}
  .lic{font-size:11.5px;font-weight:700;color:#b9ffd6;background:color-mix(in srgb,#2dd36f 15%,transparent);
    border:1px solid color-mix(in srgb,#2dd36f 40%,transparent);padding:3px 10px;border-radius:999px}
  .live{font-size:11px;color:var(--tx2);display:flex;align-items:center;gap:6px}
  .dot{width:7px;height:7px;border-radius:50%;background:#2dd36f;box-shadow:0 0 8px #2dd36f}
  .dot.off{background:#e0564f;box-shadow:0 0 8px #e0564f;animation:pulse 1.2s infinite}
  @keyframes pulse{50%{opacity:.4}}

  /* TABS */
  .tabs{display:flex;gap:6px;margin:2px 0 18px;background:var(--card2);border:1px solid var(--bd);
    border-radius:14px;padding:5px}
  .tab{flex:1;text-align:center;padding:10px 6px;border-radius:10px;color:var(--tx2);font-weight:700;font-size:13.5px;
    cursor:pointer;transition:.18s;border:1px solid transparent}
  .tab.on{color:#fff;background:linear-gradient(135deg,color-mix(in srgb,var(--acc) 26%,transparent),color-mix(in srgb,var(--acc2) 20%,transparent));
    border-color:color-mix(in srgb,var(--acc) 50%,transparent);box-shadow:0 6px 18px -10px var(--acc)}

  /* CARDS */
  .card{background:linear-gradient(180deg,var(--card) 0%,var(--card2) 100%);border:1px solid var(--bd);border-radius:16px;
    padding:6px 16px 10px;margin-bottom:14px;position:relative;overflow:hidden;animation:rise .45s ease both}
  .card::before{content:"";position:absolute;inset:0 0 auto 0;height:1px;background:linear-gradient(90deg,transparent,color-mix(in srgb,var(--acc) 60%,transparent),transparent)}
  .ch{display:flex;align-items:center;font-weight:800;padding:13px 0 4px;font-size:13px;letter-spacing:.4px;color:#e9f1fd}
  .ch i{width:16px;height:16px;margin-right:9px;color:var(--acc2);display:inline-flex}
  .row{display:flex;align-items:center;justify-content:space-between;padding:11px 2px;border-bottom:1px solid rgba(255,255,255,.045)}
  .row:last-child{border-bottom:0}
  .row label{font-size:14px;font-weight:500}
  .sw{width:46px;height:27px;border-radius:999px;background:#223550;position:relative;cursor:pointer;transition:.2s;flex:none;border:1px solid #2c415f}
  .sw::after{content:"";position:absolute;top:3px;left:3px;width:21px;height:21px;border-radius:50%;background:#eaf3ff;transition:.2s;box-shadow:0 2px 5px rgba(0,0,0,.4)}
  .sw.on{background:linear-gradient(135deg,var(--acc),var(--acc2));border-color:transparent;box-shadow:0 0 16px -2px var(--acc)}
  .sw.on::after{left:22px}
  .sld{padding:13px 2px;border-bottom:1px solid rgba(255,255,255,.045)}
  .sld:last-child{border-bottom:0}
  .sld .t{display:flex;justify-content:space-between;font-size:14px;margin-bottom:11px;font-weight:500}
  .sld .t b{color:var(--acc2);font-weight:800;font-variant-numeric:tabular-nums}
  input[type=range]{-webkit-appearance:none;width:100%;height:7px;border-radius:7px;outline:none;cursor:pointer}
  input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:19px;height:19px;border-radius:50%;background:#fff;cursor:pointer;
    box-shadow:0 2px 6px rgba(0,0,0,.5),0 0 0 4px color-mix(in srgb,var(--acc) 30%,transparent);margin-top:-6px}
  input[type=color]{width:46px;height:30px;border:none;background:none;cursor:pointer;padding:0}
  .prow{display:flex;gap:8px;align-items:center;padding:10px 0;border-bottom:1px solid rgba(255,255,255,.045)}
  .prow:last-child{border-bottom:0}
  .prow .nm{flex:1;font-weight:600}
  button.b{border:1px solid var(--bd);background:var(--card2);color:var(--tx);border-radius:10px;padding:9px 13px;font-weight:700;cursor:pointer;font-size:13px;transition:.15s}
  button.b:active{transform:translateY(1px)}
  button.b.acc{background:linear-gradient(135deg,var(--acc),var(--acc2));color:#0a1020;border-color:transparent;box-shadow:0 8px 20px -10px var(--acc)}
  button.b.red{background:#3a1420;color:#ff9b9b;border-color:#5a2030}
  button.full{width:100%;padding:12px}
  input.txt{background:var(--card2);border:1px solid var(--bd);color:var(--tx);border-radius:10px;padding:11px 12px;font-size:14px;width:100%;outline:none;transition:.2s}
  input.txt:focus{border-color:var(--acc);box-shadow:0 0 0 3px color-mix(in srgb,var(--acc) 20%,transparent)}
  .muted{color:var(--tx2);font-size:12.5px;padding:4px 0}
  .hide{display:none}
  .toast{position:fixed;left:50%;bottom:22px;transform:translateX(-50%) translateY(20px);background:#0e1a2c;border:1px solid var(--bd);
    color:#eaf3ff;padding:10px 18px;border-radius:12px;font-size:13px;font-weight:600;opacity:0;transition:.25s;z-index:9;box-shadow:0 12px 30px -10px #000}
  .toast.on{opacity:1;transform:translateX(-50%) translateY(0)}
  @keyframes rise{from{opacity:0;transform:translateY(10px)}to{opacity:1;transform:translateY(0)}}
</style>
</head>
<body>
<div class="wrap">
  <div id="gate" class="gate">
    <div class="badge">ZT</div>
    <h1>Zintix</h1>
    <p>Lizenzschlüssel eingeben, um deine Settings zu steuern.</p>
    <div class="field">
      <input id="tok" type="password" placeholder="ZINTIX-XXXXXXXX…" autocomplete="off" spellcheck="false"
             onkeydown="if(event.key==='Enter')saveTok()">
    </div>
    <button onclick="saveTok()">Verbinden</button>
    <div id="gerr" class="gerr"></div>
  </div>

  <div id="app" class="hide">
    <div class="top">
      <div class="badge">ZT</div>
      <div><div class="brand">ZINTIX</div><div class="tag">ROB RUN</div></div>
      <div class="hgap">
        <span id="lic" class="lic"></span>
        <span class="live"><span id="ldot" class="dot off"></span><span id="ltxt">…</span></span>
      </div>
    </div>
    <div class="tabs">
      <div class="tab on" data-t="esp" onclick="tab('esp')">ESP</div>
      <div class="tab" data-t="aim" onclick="tab('aim')">Aimbot</div>
      <div class="tab" data-t="theme" onclick="tab('theme')">Theme</div>
      <div class="tab" data-t="prof" onclick="tab('prof')">Profile</div>
    </div>
    <div id="view"></div>
  </div>
</div>
<div id="toast" class="toast"></div>
<script>
var API = location.origin + "/api";
var TOK = localStorage.getItem("zx_tok") || "";
var CFG = null, REV = -1, CUR = "esp", busy = false, LIC = null;

var ESP = [
  ["esp","ESP aktiv"],["box","Box"],["skeleton","Skelett"],["name","Name"],
  ["distance","Entfernung"],["weapon","Waffe"],["health","Health-Bar"],
  ["textGlow","Text-Glow"],["skeletonGlow","Skelett-Glow"],["cleanColors","Clean-Farben"],
  ["enemyCounter","Gegner-Zähler"],["offscreenArrows","Off-Screen-Pfeile"]
];
var AIM = [["aim","Aimbot aktiv"],["silent","Silent Aim"]];

function hdrs(){ return {"content-type":"application/json","x-token":TOK}; }
function toast(m){ var t=document.getElementById("toast"); t.textContent=m; t.classList.add("on"); clearTimeout(t._h); t._h=setTimeout(function(){t.classList.remove("on");},1400); }
function saveTok(){ TOK=document.getElementById("tok").value.trim(); localStorage.setItem("zx_tok",TOK); boot(); }
function boot(){
  if(!TOK){ return; }
  fetch(API+"/config",{headers:hdrs()}).then(function(r){
    if(r.status===401){ gateErr("Lizenz ungültig, abgelaufen oder gesperrt."); return null; }
    return r.json();
  }).then(function(j){
    if(!j) return;
    document.getElementById("gate").classList.add("hide");
    document.getElementById("app").classList.remove("hide");
    apply(j); render(); poll();
  }).catch(function(){ gateErr("Keine Verbindung."); });
}
function gateErr(m){ document.getElementById("gerr").textContent=m; }
function apply(j){ CFG=j.data; REV=j.rev; LIC=j.license||null; setAccent(CFG.accent); live(true); licChip(); }
function licChip(){
  var el=document.getElementById("lic"); if(!el) return;
  if(!LIC){ el.style.display="none"; return; }
  if(LIC.admin){ el.textContent="Admin"; return; }
  if(!LIC.expires){ el.textContent="Lizenz"; return; }
  var days=Math.floor((LIC.expires-Date.now()/1000)/86400);
  el.textContent = days>3650 ? "Lizenz · ∞" : ("Lizenz · "+days+" Tage");
}
function live(ok){
  document.getElementById("ldot").className="dot"+(ok?"":" off");
  document.getElementById("ltxt").textContent=ok?("rev "+REV):"getrennt";
}
function setAccent(hex){ document.documentElement.style.setProperty("--acc",hex||"#7c5cff");
  document.documentElement.style.setProperty("--acc2",shade(hex||"#7c5cff",26)); }
function shade(hex,p){ try{var n=parseInt(hex.slice(1),16),r=(n>>16)+p,g=((n>>8)&255)+p,b=(n&255)+p;
  return "#"+(0x1000000+(Math.min(255,r)<<16)+(Math.min(255,g)<<8)+Math.min(255,b)).toString(16).slice(1);}catch(e){return hex;} }

function poll(){
  setTimeout(function(){
    fetch(API+"/config",{headers:hdrs()}).then(function(r){return r.json();}).then(function(j){
      if(j && j.rev!==REV && !busy){ apply(j); render(); } else { if(j&&j.license){LIC=j.license;licChip();} live(true); }
      poll();
    }).catch(function(){ live(false); poll(); });
  },1500);
}
var saveT=null;
function push(){
  busy=true; if(saveT) clearTimeout(saveT);
  saveT=setTimeout(function(){
    fetch(API+"/config",{method:"PUT",headers:hdrs(),body:JSON.stringify({data:CFG,by:"web"})})
      .then(function(r){return r.json();}).then(function(j){ REV=j.rev; live(true); busy=false; })
      .catch(function(){ live(false); busy=false; });
  },250);
}
function set(k,v){ CFG[k]=v; if(k==="accent") setAccent(v); push(); render(); }
function tab(t){ CUR=t; document.querySelectorAll(".tab").forEach(function(e){ e.classList.toggle("on",e.dataset.t===t); }); render(); }

function toggleRow(k,lbl){
  return '<div class="row"><label>'+lbl+'</label>'+
    '<div class="sw'+(CFG[k]?" on":"")+'" onclick="set(\\''+k+'\\','+(CFG[k]?'false':'true')+')"></div></div>';
}
function slider(k,lbl,mn,mx,suf){
  var pct=(CFG[k]-mn)/(mx-mn)*100;
  var bg='linear-gradient(90deg,var(--acc) '+pct+'%,#223550 '+pct+'%)';
  return '<div class="sld"><div class="t"><span>'+lbl+'</span><b>'+CFG[k]+(suf||'')+'</b></div>'+
    '<input type="range" min="'+mn+'" max="'+mx+'" value="'+CFG[k]+'" style="background:'+bg+'" '+
    'oninput="this.style.background=\\'linear-gradient(90deg,var(--acc) \\'+((this.value-'+mn+')/('+mx+'-'+mn+')*100)+\\'%,#223550 \\'+((this.value-'+mn+')/('+mx+'-'+mn+')*100)+\\'%)\\';set(\\''+k+'\\',parseInt(this.value))"></div>';
}
function card(title,inner){ return '<div class="card"><div class="ch">'+title+'</div>'+inner+'</div>'; }
function render(){
  if(!CFG) return;
  var v=document.getElementById("view"), h="";
  if(CUR==="esp"){
    var inner=""; ESP.forEach(function(x){ inner+=toggleRow(x[0],x[1]); });
    inner+=slider("maxDistance","Max. Entfernung",50,1000,"m");
    h+=card("ESP",inner);
  } else if(CUR==="aim"){
    var inner=""; AIM.forEach(function(x){ inner+=toggleRow(x[0],x[1]); });
    inner+=slider("fov","FOV",1,180,"°")+slider("smooth","Smoothing",1,20,"");
    h+=card("Aimbot",inner);
  } else if(CUR==="theme"){
    h+=card("Theme",'<div class="row"><label>Akzentfarbe</label>'+
      '<input type="color" value="'+(CFG.accent||"#7c5cff")+'" oninput="set(\\'accent\\',this.value)"></div>');
  } else if(CUR==="prof"){
    h+=card("Profil speichern",'<div class="prow"><input id="pn" class="txt" placeholder="Profilname"></div>'+
      '<div style="height:10px"></div><button class="b acc full" onclick="saveProf()">Aktuelle Settings speichern</button>');
    h+=card("Gespeicherte Profile",'<div id="plist" class="muted">lade…</div>');
  }
  v.innerHTML=h;
  if(CUR==="prof") loadProfs();
}
function loadProfs(){
  fetch(API+"/profiles",{headers:hdrs()}).then(function(r){return r.json();}).then(function(j){
    var el=document.getElementById("plist"); if(!el) return;
    if(!j.profiles||!j.profiles.length){ el.innerHTML="Noch keine Profile."; return; }
    el.innerHTML=j.profiles.map(function(n){ var e=n.replace(/"/g,"&quot;");
      return '<div class="prow"><span class="nm">'+n+'</span>'+
        '<button class="b acc" onclick="loadProf(\\''+e+'\\')">Laden</button>'+
        '<button class="b red" onclick="delProf(\\''+e+'\\')">×</button></div>'; }).join("");
  });
}
function saveProf(){
  var n=(document.getElementById("pn").value||"").trim(); if(!n) return;
  fetch(API+"/profiles/"+encodeURIComponent(n),{method:"PUT",headers:hdrs(),body:JSON.stringify({data:CFG})})
    .then(function(){ document.getElementById("pn").value=""; toast("Profil gespeichert"); loadProfs(); });
}
function loadProf(n){
  fetch(API+"/profiles/"+encodeURIComponent(n),{headers:hdrs()}).then(function(r){return r.json();}).then(function(j){
    if(j.data){ CFG=j.data; setAccent(CFG.accent); push(); render(); toast("Profil geladen"); }
  });
}
function delProf(n){ fetch(API+"/profiles/"+encodeURIComponent(n),{method:"DELETE",headers:hdrs()}).then(function(){ loadProfs(); }); }
if(TOK){ document.getElementById("tok").value=TOK; boot(); }
</script>
</body>
</html>`;
