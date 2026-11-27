// Zintix Web-Menü — Cloudflare Worker
// Hält die Cheat-Settings (+ benannte Profile) in KV, token-gesichert, und
// liefert die Weboberfläche. Der Cheat pollt GET /api/config und wendet
// Änderungen an; die Weboberfläche schreibt per PUT /api/config.
//
// Bindings (in wrangler.toml / Dashboard):
//   KV namespace  -> ZINTIX_KV
//   Secret        -> ZINTIX_TOKEN   (geheimer Zugangstoken, gleich im Cheat)

const DEFAULT_CONFIG = {
  esp: true, box: true, skeleton: true, name: true, distance: true,
  weapon: true, health: true, textGlow: true, skeletonGlow: true,
  cleanColors: true, enemyCounter: false, offscreenArrows: false,
  maxDistance: 1000,
  aim: true, silent: true, fov: 14, smooth: 5,
  accent: "#7c5cff"
};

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
function tokenOk(req, env) {
  const u = new URL(req.url);
  const t = req.headers.get("x-token") || u.searchParams.get("token") || "";
  return !!env.ZINTIX_TOKEN && t === env.ZINTIX_TOKEN;
}

export default {
  async fetch(req, env) {
    const url = new URL(req.url);
    if (req.method === "OPTIONS") return json({});

    if (url.pathname === "/" || url.pathname === "") {
      return new Response(HTML, { headers: { "content-type": "text/html;charset=utf-8" } });
    }

    if (url.pathname.startsWith("/api/")) {
      if (!tokenOk(req, env)) return json({ error: "unauthorized" }, 401);
      const kv = env.ZINTIX_KV;

      if (url.pathname === "/api/config" && req.method === "GET") {
        const raw = await kv.get("config");
        return json(raw ? JSON.parse(raw) : { rev: 0, data: DEFAULT_CONFIG, updatedBy: "default" });
      }
      if (url.pathname === "/api/config" && req.method === "PUT") {
        const body = await req.json().catch(() => ({}));
        const raw = await kv.get("config");
        const prev = raw ? JSON.parse(raw) : { rev: 0 };
        const cfg = {
          rev: (prev.rev || 0) + 1,
          data: Object.assign({}, DEFAULT_CONFIG, body.data || body || {}),
          updatedBy: body.by || "web",
          ts: Date.now()
        };
        await kv.put("config", JSON.stringify(cfg));
        return json(cfg);
      }

      if (url.pathname === "/api/profiles" && req.method === "GET") {
        const list = await kv.list({ prefix: "profile:" });
        return json({ profiles: list.keys.map(k => k.name.slice(8)) });
      }
      const pm = url.pathname.match(/^\/api\/profiles\/(.+)$/);
      if (pm) {
        const name = decodeURIComponent(pm[1]).slice(0, 48);
        if (req.method === "PUT") {
          const body = await req.json().catch(() => ({}));
          await kv.put("profile:" + name, JSON.stringify(Object.assign({}, DEFAULT_CONFIG, body.data || body || {})));
          return json({ ok: true });
        }
        if (req.method === "GET") {
          const raw = await kv.get("profile:" + name);
          return json({ data: raw ? JSON.parse(raw) : null });
        }
        if (req.method === "DELETE") {
          await kv.delete("profile:" + name);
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
<title>Zintix</title>
<style>
  :root{ --acc:#7c5cff; --bg:#070d1a; --card:#0f1b2e; --card2:#0b1526; --bd:#1c2b45; --tx:#c3d4ec; --tx2:#7f93ad; }
  *{box-sizing:border-box; -webkit-tap-highlight-color:transparent}
  body{margin:0;background:radial-gradient(1200px 600px at 50% -10%,#10213f 0%,var(--bg) 60%);color:var(--tx);
       font-family:'Inter',system-ui,-apple-system,Segoe UI,Roboto,sans-serif;min-height:100vh}
  .wrap{max-width:680px;margin:0 auto;padding:18px 16px 60px}
  .top{display:flex;align-items:center;gap:12px;padding:6px 2px 16px}
  .badge{width:40px;height:40px;border-radius:11px;background:var(--acc);display:flex;align-items:center;justify-content:center;
         font-weight:800;color:#0a1020;font-size:17px;box-shadow:0 6px 20px -6px var(--acc)}
  .brand{font-weight:800;letter-spacing:.5px;font-size:20px}
  .tag{font-size:11px;color:var(--acc);font-weight:700;letter-spacing:2px;margin-top:-2px}
  .live{margin-left:auto;font-size:12px;color:var(--tx2);display:flex;align-items:center;gap:6px}
  .dot{width:8px;height:8px;border-radius:50%;background:#2dd36f;box-shadow:0 0 8px #2dd36f}
  .dot.off{background:#e0564f;box-shadow:0 0 8px #e0564f}
  .tabs{display:flex;gap:6px;margin:4px 0 16px;flex-wrap:wrap}
  .tab{padding:8px 16px;border-radius:999px;background:transparent;color:var(--tx2);border:1px solid transparent;
       font-weight:600;font-size:14px;cursor:pointer;transition:.15s}
  .tab.on{background:color-mix(in srgb,var(--acc) 18%,transparent);color:#fff;border-color:color-mix(in srgb,var(--acc) 55%,transparent)}
  .card{background:linear-gradient(180deg,var(--card) 0%,var(--card2) 100%);border:1px solid var(--bd);border-radius:14px;
        padding:14px 16px;margin-bottom:14px}
  .ch{display:flex;align-items:center;font-weight:700;margin-bottom:10px;font-size:14px}
  .ch::before{content:"";width:3px;height:14px;background:var(--acc);border-radius:2px;margin-right:9px}
  .row{display:flex;align-items:center;justify-content:space-between;padding:9px 2px;border-bottom:1px solid rgba(255,255,255,.04)}
  .row:last-child{border-bottom:0}
  .row label{font-size:14px}
  .sw{width:46px;height:26px;border-radius:999px;background:#243a5c;position:relative;cursor:pointer;transition:.18s;flex:none}
  .sw::after{content:"";position:absolute;top:3px;left:3px;width:20px;height:20px;border-radius:50%;background:#eaf3ff;transition:.18s}
  .sw.on{background:var(--acc);box-shadow:0 0 14px -2px var(--acc)}
  .sw.on::after{left:23px}
  .sld{display:flex;flex-direction:column;padding:10px 2px;gap:8px;border-bottom:1px solid rgba(255,255,255,.04)}
  .sld .t{display:flex;justify-content:space-between;font-size:14px}
  .sld .t b{color:var(--acc)}
  input[type=range]{-webkit-appearance:none;width:100%;height:6px;border-radius:6px;background:#243a5c;outline:none}
  input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:18px;height:18px;border-radius:50%;background:#eaf3ff;cursor:pointer;box-shadow:0 0 0 4px color-mix(in srgb,var(--acc) 35%,transparent)}
  input[type=color]{width:42px;height:28px;border:none;background:none;cursor:pointer}
  .prow{display:flex;gap:8px;align-items:center;padding:8px 0;border-bottom:1px solid rgba(255,255,255,.04)}
  .prow .nm{flex:1;font-weight:600}
  button.b{border:1px solid var(--bd);background:var(--card2);color:var(--tx);border-radius:9px;padding:8px 12px;font-weight:600;cursor:pointer;font-size:13px}
  button.b.acc{background:var(--acc);color:#0a1020;border-color:transparent}
  button.b.red{background:#3a1420;color:#ff8f8f;border-color:#5a2030}
  input.txt{background:var(--card2);border:1px solid var(--bd);color:var(--tx);border-radius:9px;padding:9px 11px;font-size:14px;width:100%}
  .gate{max-width:360px;margin:16vh auto;text-align:center}
  .gate h1{font-size:22px;margin:14px 0 6px}
  .gate p{color:var(--tx2);font-size:13px;margin:0 0 18px}
  .muted{color:var(--tx2);font-size:12px}
  .hide{display:none}
</style>
</head>
<body>
<div class="wrap">
  <div id="gate" class="gate">
    <div class="badge" style="margin:0 auto">ZT</div>
    <h1>Zintix Web-Menü</h1>
    <p>Gib deinen Zugangs-Token ein, um die Settings zu steuern.</p>
    <input id="tok" class="txt" type="password" placeholder="Token" autocomplete="off">
    <div style="height:10px"></div>
    <button class="b acc" style="width:100%" onclick="saveTok()">Verbinden</button>
    <div id="gerr" class="muted" style="color:#ff8f8f;margin-top:10px"></div>
  </div>

  <div id="app" class="hide">
    <div class="top">
      <div class="badge">ZT</div>
      <div><div class="brand">ZINTIX</div><div class="tag">ROB RUN</div></div>
      <div class="live"><span id="ldot" class="dot off"></span><span id="ltxt">…</span></div>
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
<script>
var API = location.origin + "/api";
var TOK = localStorage.getItem("zx_tok") || "";
var CFG = null, REV = -1, CUR = "esp", busy = false;

var ESP = [
  ["esp","ESP aktiv"],["box","Box"],["skeleton","Skelett"],["name","Name"],
  ["distance","Entfernung"],["weapon","Waffe"],["health","Health-Bar"],
  ["textGlow","Text-Glow"],["skeletonGlow","Skelett-Glow"],["cleanColors","Clean-Farben"],
  ["enemyCounter","Gegner-Zähler"],["offscreenArrows","Off-Screen-Pfeile"]
];
var AIM = [["aim","Aimbot aktiv"],["silent","Silent Aim"]];

function hdrs(){ return {"content-type":"application/json","x-token":TOK}; }
function saveTok(){
  TOK = document.getElementById("tok").value.trim();
  localStorage.setItem("zx_tok", TOK);
  boot();
}
function boot(){
  fetch(API+"/config",{headers:hdrs()}).then(function(r){
    if(r.status===401){ gateErr("Token falsch."); return null; }
    return r.json();
  }).then(function(j){
    if(!j) return;
    document.getElementById("gate").classList.add("hide");
    document.getElementById("app").classList.remove("hide");
    apply(j); render(); poll();
  }).catch(function(){ gateErr("Keine Verbindung."); });
}
function gateErr(m){ document.getElementById("gerr").textContent = m; }
function apply(j){ CFG=j.data; REV=j.rev; setAccent(CFG.accent); live(true); }
function live(ok){
  document.getElementById("ldot").className = "dot"+(ok?"":" off");
  document.getElementById("ltxt").textContent = ok ? ("rev "+REV) : "getrennt";
}
function setAccent(hex){ document.documentElement.style.setProperty("--acc", hex||"#7c5cff"); }

function poll(){
  setTimeout(function(){
    fetch(API+"/config",{headers:hdrs()}).then(function(r){return r.json();}).then(function(j){
      if(j && j.rev!==REV && !busy){ apply(j); render(); } else { live(true); }
      poll();
    }).catch(function(){ live(false); poll(); });
  }, 1500);
}
var saveT=null;
function push(){
  busy=true; if(saveT) clearTimeout(saveT);
  saveT=setTimeout(function(){
    fetch(API+"/config",{method:"PUT",headers:hdrs(),body:JSON.stringify({data:CFG,by:"web"})})
      .then(function(r){return r.json();}).then(function(j){ REV=j.rev; live(true); busy=false; })
      .catch(function(){ live(false); busy=false; });
  }, 250);
}
function set(k,v){ CFG[k]=v; if(k==="accent") setAccent(v); push(); render(); }

function tab(t){ CUR=t; document.querySelectorAll(".tab").forEach(function(e){ e.classList.toggle("on", e.dataset.t===t); }); render(); }

function toggleRow(k,lbl){
  return '<div class="row"><label>'+lbl+'</label>'+
    '<div class="sw'+(CFG[k]?" on":"")+'" onclick="set(\\''+k+'\\','+(CFG[k]?'false':'true')+')"></div></div>';
}
function slider(k,lbl,mn,mx,suf){
  return '<div class="sld"><div class="t"><span>'+lbl+'</span><b>'+CFG[k]+(suf||'')+'</b></div>'+
    '<input type="range" min="'+mn+'" max="'+mx+'" value="'+CFG[k]+'" oninput="set(\\''+k+'\\',parseInt(this.value))"></div>';
}
function render(){
  if(!CFG) return;
  var v = document.getElementById("view"), h = "";
  if(CUR==="esp"){
    h += '<div class="card"><div class="ch">ESP</div>';
    ESP.forEach(function(x){ h += toggleRow(x[0],x[1]); });
    h += slider("maxDistance","Max. Entfernung",50,1000,"m");
    h += '</div>';
  } else if(CUR==="aim"){
    h += '<div class="card"><div class="ch">Aimbot</div>';
    AIM.forEach(function(x){ h += toggleRow(x[0],x[1]); });
    h += slider("fov","FOV",1,180,"°");
    h += slider("smooth","Smoothing",1,20,"");
    h += '</div>';
  } else if(CUR==="theme"){
    h += '<div class="card"><div class="ch">Theme</div>'+
         '<div class="row"><label>Akzentfarbe</label>'+
         '<input type="color" value="'+(CFG.accent||"#7c5cff")+'" oninput="set(\\'accent\\',this.value)"></div></div>';
  } else if(CUR==="prof"){
    h += '<div class="card"><div class="ch">Profil speichern</div>'+
         '<div class="prow"><input id="pn" class="txt" placeholder="Profilname"></div>'+
         '<div style="height:8px"></div><button class="b acc" style="width:100%" onclick="saveProf()">Aktuelle Settings speichern</button></div>'+
         '<div class="card"><div class="ch">Profile</div><div id="plist" class="muted">lade…</div></div>';
  }
  v.innerHTML = h;
  if(CUR==="prof") loadProfs();
}
function loadProfs(){
  fetch(API+"/profiles",{headers:hdrs()}).then(function(r){return r.json();}).then(function(j){
    var el=document.getElementById("plist"); if(!el) return;
    if(!j.profiles||!j.profiles.length){ el.innerHTML="Noch keine Profile."; return; }
    el.innerHTML = j.profiles.map(function(n){
      var e = n.replace(/"/g,"&quot;");
      return '<div class="prow"><span class="nm">'+n+'</span>'+
        '<button class="b acc" onclick="loadProf(\\''+e+'\\')">Laden</button>'+
        '<button class="b red" onclick="delProf(\\''+e+'\\')">×</button></div>';
    }).join("");
  });
}
function saveProf(){
  var n=(document.getElementById("pn").value||"").trim(); if(!n) return;
  fetch(API+"/profiles/"+encodeURIComponent(n),{method:"PUT",headers:hdrs(),body:JSON.stringify({data:CFG})})
    .then(function(){ document.getElementById("pn").value=""; loadProfs(); });
}
function loadProf(n){
  fetch(API+"/profiles/"+encodeURIComponent(n),{headers:hdrs()}).then(function(r){return r.json();}).then(function(j){
    if(j.data){ CFG=j.data; setAccent(CFG.accent); push(); render(); }
  });
}
function delProf(n){
  fetch(API+"/profiles/"+encodeURIComponent(n),{method:"DELETE",headers:hdrs()}).then(function(){ loadProfs(); });
}
if(TOK){ document.getElementById("tok").value=TOK; boot(); }
</script>
</body>
</html>`;
