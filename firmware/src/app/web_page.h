// Die Admin-Seite, so wie sie der Browser bekommt. Holt alle 3 s /api/state und schickt Aenderungen per POST.
#pragma once
#include <pgmspace.h>

static const char WEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="de"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>MiniCasino Admin</title>
<style>
:root{--bg:#0B0B16;--tile:#17172E;--deep:#0E0D20;--line:#2A2A50;--pink:#FF4FA3;--cyan:#36E2FF;--text:#EDEBFF;--muted:#8E8BB8;--green:#3DFFA0;--red:#FF4D6D;--gold:#FFD84D}
*{box-sizing:border-box}
body{margin:0 auto;max-width:760px;background:var(--bg);color:var(--text);font:15px/1.4 system-ui,-apple-system,Segoe UI,sans-serif;padding:16px}
h1{font-size:22px;margin:4px 0 2px}h1 b{color:var(--pink)}
.sub{color:var(--muted);font-size:13px}
h2{font-size:12px;color:var(--muted);font-weight:600;margin:22px 0 8px;text-transform:uppercase;letter-spacing:.08em}
.card{background:var(--tile);border:1px solid var(--line);border-radius:14px;padding:14px;margin-bottom:10px}
.card.cur{border-color:var(--cyan);box-shadow:0 0 14px #36e2ff2e}
.row{display:flex;gap:8px;align-items:baseline;flex-wrap:wrap}
.name{font-weight:700;font-size:17px}.tag{color:var(--muted);font-size:12px;font-family:ui-monospace,monospace}
.tag.on{color:var(--cyan)}.bal{margin-left:auto;font-weight:700;color:var(--gold);font-size:18px}
.stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(112px,1fr));gap:6px;margin:10px 0 4px}
.stat{background:var(--deep);border-radius:9px;padding:6px 9px}.stat span{display:block;color:var(--muted);font-size:11px}.stat b{font-size:15px}
.pos{color:var(--green)}.neg{color:var(--red)}
label{font-size:12px;color:var(--muted);display:block;margin-bottom:3px}
input{background:var(--deep);border:1px solid var(--line);color:var(--text);border-radius:9px;padding:9px 10px;font:inherit;width:100%}
input:focus{outline:none;border-color:var(--cyan)}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));gap:8px;margin-top:8px}
.btns{display:flex;gap:6px;flex-wrap:wrap;margin-top:10px}
button{background:#211F44;color:var(--text);border:1px solid var(--line);border-radius:999px;padding:8px 14px;font:inherit;cursor:pointer}
button.p{border-color:var(--pink);background:#3a1430}button.c{border-color:var(--cyan)}button.d{border-color:var(--red);color:var(--red);background:transparent}
details summary{cursor:pointer;color:var(--cyan);font-size:13px;margin-top:6px}
table{width:100%;border-collapse:collapse;font-size:13px;margin-top:10px}
td,th{padding:3px 4px;text-align:right}td:first-child,th:first-child{text-align:left}th{color:var(--muted);font-weight:500}
ol{margin:0;padding-left:22px}ol li{margin:4px 0}ol li b{float:right;color:var(--gold)}ol li:first-child{color:var(--gold)}
.note{color:var(--muted);font-size:12px;margin-top:8px}
#msg{position:fixed;left:50%;bottom:16px;transform:translateX(-50%);background:var(--tile);border:1px solid var(--cyan);border-radius:999px;padding:9px 18px;opacity:0;transition:opacity .3s;pointer-events:none}
#msg.on{opacity:1}#msg.err{border-color:var(--red)}
</style></head><body>
<h1>Mini<b>Casino</b> Admin</h1>
<div class="sub" id="sub">verbinde …</div>
<h2>Bestenliste</h2><div class="card"><ol id="board"></ol><div class="note" id="records"></div></div>
<h2>Konten</h2><div id="acc"></div>
<h2>Einstellungen</h2>
<div class="card">
<div class="grid">
<div><label>Startguthaben für neue Karten</label><input id="s_start" type="number" min="0" inputmode="numeric"></div>
<div><label>Nachschub: so oft tippen</label><input id="s_taps" type="number" min="1" max="10000" inputmode="numeric"></div>
<div><label>Nachschub: so viele Chips</label><input id="s_reward" type="number" min="0" inputmode="numeric"></div>
</div>
<div class="btns"><button class="p" onclick="saveSettings()">Speichern</button></div>
<div class="note">Neue Karten bekommen beim ersten Auflegen ein eigenes Konto mit dem Startguthaben.</div>
</div>
<h2>Zurücksetzen</h2>
<div class="card">
<div class="note" style="margin-top:0">Löscht alle Konten, die ganze Statistik und die Einstellungen. Danach ist niemand angemeldet; jede Karte bekommt beim nächsten Auflegen ein neues Konto mit Startguthaben. Das WLAN bleibt an.</div>
<div class="btns"><button class="d" onclick="resetAll()">Alles zurücksetzen</button></div>
</div>
<div id="msg"></div>
<script>
let S=null;const open=new Set();
const $=id=>document.getElementById(id);
const fmt=n=>Number(n).toLocaleString('de-DE');
const esc=s=>String(s).replace(/[&<>"']/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;',"'":'&#39;'}[c]));
function msg(t,err){const m=$('msg');m.textContent=t;m.className='on'+(err?' err':'');clearTimeout(m.t);m.t=setTimeout(()=>m.className='',2200)}
async function post(url,data){
  try{const r=await fetch(url,{method:'POST',body:new URLSearchParams(data)});const t=await r.text();msg(t||(r.ok?'OK':'Fehler'),!r.ok);await load(true);return r.ok}
  catch(e){msg('Keine Verbindung zum Casino',true);return false}
}
function net(a){const v=a.paid-a.wagered;return `<b class="${v<0?'neg':v>0?'pos':''}">${v>0?'+':v<0?'–':''}${fmt(Math.abs(v))}</b>`}
function stat(t,v){return `<div class="stat"><span>${t}</span>${v}</div>`}
function card(a){
  const cur=a.id==S.cur,pct=a.rounds?Math.round(a.wins*100/a.rounds):0;
  const games=S.games.map((g,i)=>{const x=a.games[i];return x[0]?`<tr><td>${esc(g)}</td><td>${fmt(x[0])}</td><td>${Math.round(x[1]*100/x[0])} %</td><td>${x[2]?'+'+fmt(x[2]):'–'}</td><td>${x[3]?'×'+(x[3]/100).toFixed(2).replace('.',','):'–'}</td></tr>`:''}).join('');
  let btn=`<button class="p" onclick="saveAcc(${a.id})">Speichern</button>`;
  if(!cur)btn+=`<button class="c" onclick="act(${a.id},'login')">Anmelden</button>`;else if(a.id)btn+=`<button class="c" onclick="act(${a.id},'logout')">Abmelden</button>`;
  btn+=`<button onclick="resetAcc(${a.id})">Statistik zurücksetzen</button>`;
  if(a.id)btn+=`<button class="d" onclick="delAcc(${a.id})">Löschen</button>`;
  return `<div class="card${cur?' cur':''}">
  <div class="row"><span class="name">${esc(a.name)}</span><span class="tag">${a.uid?'Karte '+esc(a.uid):'ohne Karte'}</span>${cur?'<span class="tag on">angemeldet</span>':''}<span class="bal">${fmt(a.bal)}</span></div>
  <div class="stats">${stat('Runden',`<b>${fmt(a.rounds)}</b>`)}${stat('Gewonnen',`<b>${pct} %</b>`)}${stat('Bilanz',net(a))}${stat('Pleite',`<b>${a.bankrupt}×</b>`)}${stat('Größter Gewinn',`<b>${a.bigWin?'+'+fmt(a.bigWin):'–'}</b>`)}${stat('Höchster Stand',`<b>${fmt(a.peak)}</b>`)}</div>
  <details data-id="${a.id}"${open.has(a.id)?' open':''}><summary>Bearbeiten und Spiele</summary>
  <div class="grid"><div><label>Name</label><input id="n${a.id}" value="${esc(a.name)}" maxlength="15"></div>
  <div><label>Kontostand setzen</label><input id="b${a.id}" type="number" min="0" value="${a.bal}" inputmode="numeric"></div>
  <div><label>Chips dazu (minus geht auch)</label><input id="a${a.id}" type="number" placeholder="z. B. 500" inputmode="numeric"></div></div>
  <div class="btns">${btn}</div>
  ${games?`<table><tr><th>Spiel</th><th>Runden</th><th>Siege</th><th>Bester Gewinn</th><th>Faktor</th></tr>${games}</table>`:'<div class="note">Noch keine Runden gespielt.</div>'}
  <div class="note">Höchster Einsatz ${fmt(a.bigBet)} · längste Siegesserie ${a.streak} · Nachschub ${a.refills}×</div>
  </details></div>`;
}
function render(){
  const me=S.accounts.find(a=>a.id==S.cur);
  $('sub').textContent=`${S.accounts.length} Konten · angemeldet: ${me?me.name:'niemand'} · Kartenleser ${S.nfc?'verbunden':'nicht gefunden'}${S.busy?' · gerade im Spiel':''}`;
  const by=[...S.accounts].sort((a,b)=>b.bal-a.bal).slice(0,10);
  $('board').innerHTML=by.map(a=>`<li>${esc(a.name)} <b>${fmt(a.bal)}</b></li>`).join('');
  const big=[...S.accounts].sort((a,b)=>b.bigWin-a.bigWin)[0],broke=[...S.accounts].sort((a,b)=>b.bankrupt-a.bankrupt)[0];
  let r=[];if(big&&big.bigWin)r.push(`Größter Gewinn: ${esc(big.name)}, +${fmt(big.bigWin)} (${esc(S.games[big.bigWinGame]||'')})`);
  if(broke&&broke.bankrupt)r.push(`Am öftesten pleite: ${esc(broke.name)}, ${broke.bankrupt}-mal`);
  $('records').innerHTML=r.join('<br>');
  $('acc').innerHTML=S.accounts.length?S.accounts.map(card).join(''):'<div class="card note">Noch keine Karten. Jede Karte bekommt beim ersten Auflegen ein Konto.</div>';
  document.querySelectorAll('details').forEach(d=>d.addEventListener('toggle',()=>{const id=+d.dataset.id;d.open?open.add(id):open.delete(id)}));
  for(const k of ['start','taps','reward']){const el=$('s_'+k);if(document.activeElement!==el)el.value=S.settings[k]}
}
async function load(force){
  const a=document.activeElement;if(!force&&a&&a.tagName==='INPUT')return;  // nicht beim Tippen neu zeichnen
  try{const r=await fetch('/api/state',{cache:'no-store'});S=await r.json();render()}
  catch(e){$('sub').textContent='Keine Verbindung zum Casino. Bist du im WLAN MiniCasino-…?'}
}
function saveAcc(id){post('/api/account',{id,action:'save',name:$('n'+id).value.trim(),bal:$('b'+id).value,add:$('a'+id).value})}
function act(id,action){post('/api/account',{id,action})}
const nameOf=id=>(S.accounts.find(a=>a.id==id)||{}).name;
function resetAcc(id){if(confirm(`Statistik von ${nameOf(id)} zurücksetzen?`))act(id,'reset')}
function delAcc(id){if(confirm(`Konto ${nameOf(id)} löschen? Die Karte bekommt beim nächsten Auflegen ein neues Konto.`))act(id,'delete')}
function resetAll(){
  if(!confirm('Wirklich alles zurücksetzen? Konten, Statistik und Einstellungen sind danach weg.'))return;
  const c=prompt('Zum Bestätigen RESET eintippen');
  if(c!==null)post('/api/reset',{confirm:c.trim().toUpperCase()});
}
function saveSettings(){post('/api/settings',{start:$('s_start').value,taps:$('s_taps').value,reward:$('s_reward').value})}
load(true);setInterval(load,3000);
</script></body></html>)HTML";
