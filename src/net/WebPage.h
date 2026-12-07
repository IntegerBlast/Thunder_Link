// Page web unique, en flash : telephone et grand ecran. Le jeton s'insere entre
// HEAD et TAIL (reseau propre) ou reste vide (box : la page demande le code).
// Toute valeur affichee passe par textContent : jamais de HTML recu.
#pragma once

#include "../Config.h"

static const char WEB_PAGE_HEAD[] = R"PAGE(<!doctype html><html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1"><title>Thunder Link</title><style>
*{box-sizing:border-box}body{margin:0;background:#000;color:#ccff33;font:15px/1.4 ui-monospace,Consolas,monospace;padding-bottom:112px}
h1{color:#ff6a00;font-size:20px;margin:12px}h1:after{content:"\2588";animation:b 1.2s steps(2) infinite}@keyframes b{50%{opacity:0}}
#msg{margin:0 12px 12px;padding:8px;border:1px solid #2b4d00}.bad{background:#f00000;color:#fff}.warn{color:#ffe600}
.c{margin:8px 12px;padding:10px;border:1px solid #2b4d00}.c.on{border:2px solid #66ff00}.c.play{box-shadow:0 0 14px #9b5cff;border-color:#9b5cff}
.t{display:flex;justify-content:space-between;gap:8px;color:#66ff00}.n{color:#ff6a00;min-height:1.4em}
label{display:flex;align-items:center;gap:8px;margin-top:6px}label span{width:84px}label i{width:22px;font-style:normal;color:#8c9c1a}
input{font:inherit;min-width:0;accent-color:#ff6a00}input[type=range]{flex:1;height:28px}
input[type=number],#code{width:74px;background:#1a2600;color:#ff6a00;border:1px solid #2b4d00;padding:4px;text-align:right}
input:focus-visible,button:focus-visible{outline:2px solid #ff6a00}
button{font:inherit;background:#000;color:#66ff00;border:1px solid #66ff00;padding:10px 14px;cursor:pointer}
#stop{position:fixed;left:0;right:0;bottom:0;height:96px;background:#f00000;color:#fff;border:0;font-size:34px}
#foot{margin:12px;color:#8c9c1a}#login{margin:24px 12px;padding:16px;border:1px solid #66ff00}#code{width:200px;text-align:left;text-transform:uppercase}
[hidden]{display:none!important}
#list{max-height:320px;overflow:auto;border:1px solid #2b4d00;margin:8px 0}.row{display:flex;align-items:center;gap:8px;padding:4px 8px;border-bottom:1px solid #1a2600}
.row.cur{color:#ff6a00;background:#1a2600}.row .nm{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}.row .src{color:#8c9c1a;width:36px}.row button{padding:4px 10px}
#find{width:100%;background:#1a2600;color:#ff6a00;border:1px solid #2b4d00;padding:6px;font:inherit}
.trk{display:flex;align-items:center;gap:8px;margin:4px 0}.trk span{flex:1;min-width:0;overflow:hidden;text-overflow:ellipsis;white-space:nowrap}
select{font:inherit;background:#1a2600;color:#ff6a00;border:1px solid #2b4d00;padding:3px}
#mx{overflow:auto;margin:8px 0}#mx table{border-collapse:collapse}#mx td,#mx th{padding:1px 3px;text-align:center;font-weight:normal}#mx .off{opacity:.3}#mx tr.pis td{color:#ccff33;font-size:12px;cursor:pointer;max-width:44px;word-break:break-all}
#prog{height:16px;border:1px solid #2b4d00;margin-top:8px;cursor:pointer}#prog i{display:block;height:100%;width:0;background:#ff6a00}#prog.pa i{background:#ffe600}
input[type=checkbox]{width:20px;height:20px;accent-color:#66ff00}
@media(min-width:900px){body{padding:0 200px 12px 0;max-width:1700px}#stop{left:auto;top:0;bottom:0;width:184px;height:auto;font-size:44px}
#coils{display:grid;grid-template-columns:repeat(3,1fr)}#top{display:grid;grid-template-columns:1fr 1fr}#coils .c,#top .c{margin:8px 0 0 12px}}
@media(min-width:1500px){#coils{grid-template-columns:repeat(6,1fr)}#coils label{flex-wrap:wrap}#coils label input[type=range]{flex-basis:100%;order:3}}
</style></head><body>
<h1>THUNDER LINK</h1><div id="msg">connexion...</div>
<form id="login" hidden>Code affich&eacute; sur l'&eacute;cran, page WI-FI :<br><br><input id="code" maxlength="12" autocomplete="off" spellcheck="false"> <button>OUVRIR</button> <span id="bad" class="warn"></span></form>
<div id="app" hidden><div id="top">
<div class="c"><div class="t"><span>MIDI</span><span id="midi"></span></div><div id="noteBox"></div></div>
<div class="c"><div class="t"><span>TOUTES LES BOBINES</span></div><div id="all"></div></div></div>
<div id="coils"></div>
<div class="c" id="music"><div class="t"><span>MUSIQUE</span><span id="now"></span></div>
<div id="prog"><i></i></div><div style="margin-top:8px"><button id="pp">LECTURE</button> <button id="ss">ARR&Ecirc;TER</button> <span id="pmsg" class="warn"></span></div>
<div style="margin-top:8px"><input id="find" placeholder="chercher un titre" autocomplete="off"></div><div id="list"></div>
<div id="edit" hidden><div class="t"><span id="ename"></span><span id="eown"></span></div>
<div style="color:#8c9c1a;margin:6px 0">Pistes : canal d'origine, canal impos&eacute; ou muette. Puis canaux &rarr; bobines.</div>
<div id="trk"></div><div id="mx"></div><div id="pinfo" style="color:#ccff33;min-height:1.4em">toucher la ligne &laquo; pistes &raquo; : noms des pistes du canal</div>
<button id="esave">ENREGISTRER</button> <button id="egen">R&Eacute;GLAGE G&Eacute;N&Eacute;RAL</button></div></div>
<div style="margin:12px"><button id="halt">ARR&Ecirc;TER LES IMPULSIONS</button></div></div>
<div id="foot">&Eacute;chap = STOP. Armer, acquitter et lancer : uniquement sur l'&eacute;cran. // )PAGE" SIGNATURE_TEXT R"PAGE(</div>
<button id="stop">STOP</button>
<script>const EMBEDDED=")PAGE";

static const char WEB_PAGE_TAIL[] = R"PAGE(";
const $=i=>document.getElementById(i),F=[["Ontime","µs"],["Fréquence","Hz"],["Cycles",""],["Pause","ms"]],MAX=[1000,1000,250,1000],MIN=[0,1,0,0];
const N=["C","C#","D","D#","E","F","F#","G","G#","A","A#","B"];
let token=EMBEDDED||sessionStorage.getItem("t")||"",held=0,ui=[],fails=0;
const E=(t,c,p)=>{const e=document.createElement(t);if(c)e.className=c;if(p)p.appendChild(e);return e};
const post=(u,b)=>fetch(u,{method:"POST",headers:{"X-Token":token},body:b||""});
const set=b=>post("/api/set",new URLSearchParams(b).toString()).catch(()=>{});
const stop=()=>{for(let i=0;i<3;i++)setTimeout(()=>post("/api/stop").catch(()=>{}),i*150)};
$("stop").onpointerdown=stop;$("stop").onclick=e=>{if(!e.detail)stop()};$("halt").onclick=()=>set({cmd:"stoprun"});
addEventListener("keydown",e=>{if(e.key=="Escape"&&!e.repeat){e.preventDefault();stop()}},true);
const toS=(f,v)=>f==1?Math.round(Math.log(Math.max(1,v))/Math.log(1000)*1000):v,fromS=(f,s)=>f==1?Math.max(1,Math.round(Math.pow(1000,s/1000))):+s;
function throttle(fn){let t=0,last;return v=>{last=v;if(!t)t=setTimeout(()=>{t=0;fn(last)},120)}}
// une ligne : curseur + nombre a taper (Entree ou sortie du champ pour valider)
function row(p,f,name,unit,send){const l=E("label","",p);E("span","",l).textContent=name;const s=E("input","",l);s.type="range";s.min=0;s.max=f==1?1000:MAX[f];
const n=E("input","",l);n.type="number";n.min=MIN[f];n.max=MAX[f];E("i","",l).textContent=unit;const o={s,n,editing:false},go=throttle(send);
const hold=()=>{held++},drop=()=>setTimeout(()=>held=Math.max(0,held-1),600);s.onpointerdown=hold;s.onpointerup=s.onpointercancel=drop;
s.oninput=()=>{const v=fromS(f,s.value);n.value=v;o.quiet=Date.now()+600;go(v)};
n.onfocus=()=>o.editing=true;n.onblur=()=>setTimeout(()=>o.editing=false,600);
n.onchange=()=>{let v=Math.round(+n.value);if(!isFinite(v)||n.value==="")return;v=Math.min(+n.max,Math.max(MIN[f],v));n.value=v;s.value=toS(f,v);o.quiet=Date.now()+600;go(v)};
n.onkeydown=e=>{if(e.key=="Enter")n.blur()};
o.show=v=>{if(held||o.editing||(o.quiet||0)>Date.now())return;s.value=toS(f,v);n.value=v};o.top=m=>{s.max=m;n.max=m};return o}
const note=row($("noteBox"),0,"Ontime","%",v=>set({cmd:"note",value:v})); // % du max de chaque bobine
const all=F.map((x,f)=>row($("all"),f,x[0],x[1],v=>set({cmd:"transient",coil:"all",field:f,value:v})));
for(let i=0;i<6;i++){const d=E("div","c",$("coils")),t=E("div","t",d),a=E("span","",t),r=E("span","",t),n=E("div","n",d);
ui.push({d,a,r,n,rows:F.map((x,f)=>row(d,f,x[0],x[1],v=>set({cmd:"transient",coil:i,field:f,value:v})))})}
function name(k){if(k==255)return"";return k&128?"PERC":N[k%12]+(Math.floor(k/12)-1)}
const C=["E-STOP OUVERT","ÉCRAN PERDU","ARRÊT ÉCRAN","ARRÊT WEB","MOTEUR BLOQUÉ","DÉFAUT INTERNE"];
const why=m=>C.filter((_,i)=>m>>i&1).join(", ");
function ask(on){$("login").hidden=!on;$("app").hidden=on;if(on){$("msg").className="warn";$("msg").textContent="Code demandé. Le STOP fonctionne sans code."}}
$("login").onsubmit=async e=>{e.preventDefault();$("bad").textContent="";try{const r=await post("/api/login","code="+$("code").value.trim().toUpperCase());
if(r.ok){token=await r.text();sessionStorage.setItem("t",token);$("code").value="";ask(false)}else $("bad").textContent=r.status==429?"trop d'essais, attendre 30 s":"code refusé"}catch(x){$("bad").textContent="pas de réponse"}};
async function tick(){if(!token){ask(true)}else try{const a=new AbortController(),to=setTimeout(()=>a.abort(),1500),q=await fetch("/api/state",{signal:a.signal,headers:{"X-Token":token}});
if(q.status==403){clearTimeout(to);token="";sessionStorage.removeItem("t");if(EMBEDDED)location.reload();else ask(true)}else{const s=await q.json();clearTimeout(to);fails=0;ask(false);
const m=$("msg");m.className=s.trips?"bad":(s.cond||!s.estop)?"warn":"";
m.textContent=s.trips?"!! "+why(s.trips)+" : acquitter sur l'écran":s.cond?why(s.cond):(s.estop?"PRÊT":"PRÊT // E-STOP DÉSACTIVÉ")+(s.run?" // "+(s.mode==2?"QCW":s.mode?"MIDI":"TRANSIENT")+" EN MARCHE":"");
$("midi").textContent="USB "+s.usb+" // DIN "+s.din+" // VOIX "+s.voices;
const top=Math.max(...s.coils.map(c=>c.max));note.top(100);note.show(s.note);all[0].top(top);
all.forEach((r,f)=>r.show(Math.max(...s.coils.map(c=>c.p[f]))));
ui.forEach((u,i)=>u.d.hidden=i>=s.coils.length); // bobines hors service : pas de carte
s.coils.forEach((c,i)=>{const u=ui[i],on=s.armed>>i&1,notes=[0,8,16].map(b=>name(c.notes>>>b&255)).filter(x=>x).join(" ");
u.d.className="c"+(on?" on":"")+(notes||(on&&c.duty)?" play":"");u.a.textContent=(i+1)+" "+c.name+(on?" [ARMÉE]":"");u.r.textContent=(c.duty/10).toFixed(1)+" / "+(c.lim/10).toFixed(1)+" %";u.n.textContent=notes;
u.rows[0].top(c.max);u.rows.forEach((r,f)=>r.show(c.p[f]))});if(s.song)drawMusic(s.song)}
}catch(e){if(++fails>2){$("msg").className="bad";$("msg").textContent="CONNEXION PERDUE : utiliser le STOP de l'écran"}}setTimeout(tick,300)}
// ---- musique
let names=[],mem=0,listN=-1,listSel=-2,listCur=-2,trkKey="",mxKey="",mxTouch=0,last=null;
const mmss=t=>Math.floor(t/60)+":"+String(t%60).padStart(2,"0");
async function loadSongs(){try{const q=await fetch("/api/songs",{headers:{"X-Token":token}});if(!q.ok)return;const j=await q.json();names=j.names;mem=j.mem;drawList()}catch(e){}}
function drawList(){const L=$("list"),f=$("find").value.trim().toLowerCase();L.textContent="";
names.forEach((n,i)=>{if(f&&n.toLowerCase().indexOf(f)<0)return;const r=E("div","row",L);r.dataset.i=i;
E("span","",r).textContent=i+1;const nm=E("span","nm",r);nm.textContent=n;E("span","src",r).textContent=i<mem?"M\u00c9M":"SD";
const b=E("button","",r);b.textContent="\u25b6";b.title="lire";b.onclick=()=>set({cmd:"play",value:i});
const g=E("button","",r);g.textContent="\u2699";g.title="r\u00e9glages";g.onclick=()=>set({cmd:"songsel",value:i})});markList()}
function markList(){for(const r of $("list").children){const i=+r.dataset.i;r.className="row"+(last&&i==last.cur?" cur":"")}}
$("find").oninput=drawList;
$("pp").onclick=()=>{if(!last)return;if(last.st==1)set({cmd:"pause"});else if(last.st==2)set({cmd:"resume"});else set({cmd:"play",value:last.sel>=0?last.sel:Math.max(0,last.cur)})};
$("ss").onclick=()=>set({cmd:"stopsong"});
$("prog").onclick=e=>{if(!last||last.cur<0||!last.dur||(last.st!=1&&last.st!=2))return;const r=$("prog").getBoundingClientRect();set({cmd:"seek",value:Math.max(0,Math.min(last.dur,Math.round((e.clientX-r.left)/r.width*last.dur)))})};
$("esave").onclick=()=>set({cmd:"songsave"});$("egen").onclick=()=>{if(confirm("Revenir au r\u00e9glage g\u00e9n\u00e9ral (page CANAUX) pour ce titre ?"))set({cmd:"songgeneral"})};
function drawEdit(g){const ed=$("edit");ed.hidden=g.sel<0;if(g.sel<0)return;
$("ename").textContent=(g.sel+1)+" "+(names[g.sel]||"");$("eown").textContent=(g.own?"r\u00e9glage propre":"r\u00e9glage g\u00e9n\u00e9ral")+(g.dirty?" // non enregistr\u00e9":"");
const T=$("trk"),k=g.sel+"/"+g.ready+"/"+g.tracks.length;
if(k!=trkKey){trkKey=k;T.textContent="";if(!g.ready)T.textContent="analyse du fichier...";
g.tracks.forEach((t,i)=>{const d=E("div","trk",T);E("span","",d).textContent=(i+1)+"  "+(t[0]||"(sans nom)")+"  \u2014 "+t[1]+" notes";
const c=t[2]&&!(t[2]&(t[2]-1))?Math.log2(t[2])+1:0,sel=E("select","",d);
[["0","origine"+(c?" (c"+c+")":"")]].concat(Array.from({length:16},(_,n)=>[String(n+1),"canal "+(n+1)]),[["17","muette"]]).forEach(o=>{const op=E("option","",sel);op.value=o[0];op.textContent=o[1]});
sel.onchange=()=>set({cmd:"songtrack",field:i,value:sel.value})})}
T.querySelectorAll("select").forEach((x,i)=>{if(document.activeElement!==x&&g.tracks[i])x.value=String(g.tracks[i][3])});
let used=0;if(!g.ready)used=65535;else g.tracks.forEach(t=>{if(!t[1])return;used|=t[3]==0?t[2]:t[3]==17?0:1<<(t[3]-1)});
const M=$("mx"),mk=String(g.sel);
if(mk!=mxKey){mxKey=mk;M.textContent="";const tb=E("table","",M),h=E("tr","",tb);E("th","",h);
for(let ch=0;ch<16;ch++)E("th","",h).textContent=ch+1;
const pr=E("tr","pis",tb);E("th","",pr).textContent="pistes";for(let ch=0;ch<16;ch++)E("td","",pr);
for(let b=0;b<6;b++){const tr=E("tr","",tb);E("th","",tr).textContent="B"+(b+1);
for(let ch=0;ch<16;ch++){const td=E("td","",tr),x=E("input","",td);x.type="checkbox";x.dataset.ch=ch;x.dataset.b=b;
x.onchange=()=>{mxTouch=Date.now()+900;set({cmd:"songcell",field:ch,coil:b,value:x.checked?1:0})}}}}
M.querySelectorAll("input").forEach(x=>{const ch=+x.dataset.ch,b=+x.dataset.b;if(mxTouch<Date.now())x.checked=!!(g.mx[ch]>>b&1);x.parentNode.className=used>>ch&1?"":"off"});
M.querySelectorAll("th").forEach((th,i)=>{if(i>0&&i<=16)th.className=used>>(i-1)&1?"":"off"});
// pistes qui jouent sur chaque canal (numero ; noms au survol / toucher)
const pc=M.querySelectorAll("tr.pis td");pc.forEach((td,ch)=>{const L=[];g.tracks.forEach((t,k)=>{if(!t[1])return;const m=t[3]==0?t[2]:t[3]==17?0:1<<(t[3]-1);if(m>>ch&1)L.push(k+1)});
td.textContent=L.join(" ");td.title=L.map(k=>k+" "+(g.tracks[k-1][0]||"(sans nom)")).join(", ");td.onclick=()=>{$("pinfo").textContent="Canal "+(ch+1)+" : "+(td.title||"aucune piste")}})}
function drawMusic(g){last=g;if(g.n!=listN){listN=g.n;loadSongs()}
const ST=["","LECTURE","PAUSE","FIN","ERREUR"];$("now").textContent=g.cur>=0?ST[g.st]+" \u2014 "+g.title+"  "+mmss(g.pos)+" / "+mmss(g.dur):"";
$("prog").firstChild.style.width=(g.cur>=0&&g.dur?Math.min(100,100*g.pos/g.dur):0)+"%";$("prog").className=g.st==2?"pa":"";
$("pp").textContent=g.st==1?"PAUSE":g.st==2?"REPRENDRE":"LECTURE";$("pmsg").textContent=g.msg||g.pb;
if(g.cur!=listCur){listCur=g.cur;markList()}drawEdit(g)}
tick();</script></body></html>)PAGE";
