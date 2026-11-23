#include <Arduino.h>

#include "panel_web.h"

const char PANEL_HTML[] PROGMEM = R"html(<!DOCTYPE html>
<html lang="es"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Estación ambiental del aula</title>
<style>
:root{--fondo:#f3f4f6;--tarjeta:#fff;--texto:#1f2933;--sub:#52606d;--borde:#d9dee4;--acento:#1d4ed8}
*{box-sizing:border-box}
body{margin:0;font:15px/1.45 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;background:var(--fondo);color:var(--texto)}
header{background:#1f2933;color:#fff;padding:12px 16px;display:flex;flex-wrap:wrap;gap:4px 16px;align-items:baseline;justify-content:space-between}
header h1{margin:0;font-size:18px;font-weight:600}
#red{font-size:13px;color:#cbd2d9}
main{max-width:1040px;margin:0 auto;padding:12px;display:grid;gap:12px}
.fila{display:grid;gap:12px;grid-template-columns:repeat(auto-fit,minmax(210px,1fr))}
.tarjeta{background:var(--tarjeta);border:1px solid var(--borde);border-radius:8px;padding:12px 14px}
.et{font-size:12px;color:var(--sub);text-transform:uppercase;letter-spacing:.04em}
.valor{font-size:32px;font-weight:600;font-variant-numeric:tabular-nums}
.valor small{font-size:14px;font-weight:400;color:var(--sub)}
.confort{display:flex;flex-wrap:wrap;align-items:center;gap:12px 20px}
#estado{padding:6px 14px;border-radius:6px;color:#fff;font-weight:600;background:#52606d}
#alarmas span{display:inline-block;margin:2px 6px 2px 0;padding:3px 8px;border-radius:4px;font-size:13px;background:#eef0f3;color:var(--sub)}
#alarmas span.on{background:#fde8e8;color:#9b1c1c;font-weight:600}
canvas{display:block;width:100%;height:120px}
form{display:grid;gap:10px;grid-template-columns:repeat(auto-fit,minmax(150px,1fr));align-items:end}
label{display:grid;gap:3px;font-size:13px;color:var(--sub)}
input{font:inherit;padding:6px 8px;border:1px solid var(--borde);border-radius:6px;min-width:0}
button{font:inherit;padding:7px 12px;border-radius:6px;border:1px solid var(--acento);background:var(--acento);color:#fff;cursor:pointer}
button.sec{background:#fff;color:var(--acento)}
button.sec.activo{background:var(--acento);color:#fff}
button:focus-visible,input:focus-visible{outline:2px solid #f59e0b;outline-offset:2px}
.botones{display:flex;flex-wrap:wrap;gap:6px;margin-top:6px}
#aviso{font-size:13px;min-height:1.3em;margin-top:6px}
#titulo_hist{margin-bottom:8px}
</style></head><body>
<header><h1>Estación ambiental del aula</h1><div id="red">Conectando…</div></header>
<main>
<section class="tarjeta confort">
  <div><div class="et">Índice de confort</div><div class="valor"><span id="indice_confort">--</span> <small>/ 100</small></div></div>
  <div id="estado">--</div>
  <div id="alarmas"></div>
</section>
<section class="fila">
  <div class="tarjeta"><div class="et">Temperatura</div><div class="valor"><span id="temperatura">--</span> <small>°C</small></div></div>
  <div class="tarjeta"><div class="et">Luz</div><div class="valor"><span id="luz">--</span> <small>%</small></div></div>
  <div class="tarjeta"><div class="et">Ruido · promedio 10 s</div><div class="valor"><span id="ruido">--</span> <small>% · pico <span id="ruido_inst">--</span> %</small></div></div>
</section>
<section class="tarjeta"><div class="et" id="titulo_hist">Historial</div><div class="fila" id="graficos"></div></section>
<section class="fila">
  <div class="tarjeta">
    <div class="et">Variable en el display</div>
    <div class="botones" id="vars"></div>
    <div class="et" style="margin-top:12px">Buzzer</div>
    <div class="botones"><button type="button" id="btn_silencio">Silenciar</button></div>
  </div>
  <div class="tarjeta">
    <div class="et">Umbrales de confort</div>
    <form id="form_umbrales">
      <label>Temperatura mínima (°C)<input name="temp_min" type="number" step="0.5" min="0" max="50" required></label>
      <label>Temperatura máxima (°C)<input name="temp_max" type="number" step="0.5" min="0" max="50" required></label>
      <label>Luz mínima (%)<input name="luz_min" type="number" step="1" min="0" max="95" required></label>
      <label>Ruido máximo (%)<input name="ruido_max" type="number" step="1" min="5" max="100" required></label>
      <button type="submit">Guardar umbrales</button>
    </form>
    <div id="aviso" role="status"></div>
  </div>
</section>
</main>
<script>
const $ = id => document.getElementById(id);
const SERIES = [
  {k:'temperatura', t:'Temperatura (°C)', c:'#c2410c', d:1},
  {k:'luz', t:'Luz (%)', c:'#a16207', d:0, min:0, max:100},
  {k:'ruido', t:'Ruido (%)', c:'#6d28d9', d:0, min:0, max:100},
  {k:'indice', t:'Índice de confort', c:'#15803d', d:0, min:0, max:100}
];
const ESTADOS = {confortable:['Confortable','#15803d'], aceptable:['Aceptable','#a16207'], incomodo:['Incómodo','#b91c1c']};
// Mantener sincronizado con tipos.h, alarmas.cpp y config.h (las claves deben coincidir con el firmware).
const ALARMAS = [['alarma_ruido_sostenido','Ruido sostenido'],['alarma_temperatura','Temperatura fuera de rango'],['alarma_poca_luz','Poca iluminación']];
const VARS = [['temperatura','Temperatura'],['luz','Luz'],['ruido','Ruido'],['confort','Confort'],['hora','Hora']];
const CAMPOS_UMBRAL = ['temp_min', 'temp_max', 'luz_min', 'ruido_max'];
let est = null, hist = null, umbralesVistos = '';

$('graficos').innerHTML = SERIES.map(s => `<div><div class="et">${s.t}</div><canvas id="g_${s.k}"></canvas></div>`).join('');
$('vars').innerHTML = VARS.map(([k, t]) => `<button type="button" class="sec" data-var="${k}">${t}</button>`).join('');

function aviso(txt, error) { const a = $('aviso'); a.textContent = txt; a.style.color = error ? '#9b1c1c' : '#15803d'; }
function num(v, d) { return v == null ? '--' : Number(v).toFixed(d); }

async function enviar(url, datos) {
  try {
    // Cabecera propia exigida en todos los POST como protección CSRF (obliga a preflight CORS).
    const r = await fetch(url, {
      method: 'POST',
      headers: {'X-Estacion': '1'},
      body: new URLSearchParams(datos)
    });
    const j = await r.json();
    if (j.ok && url === '/api/silencio' && Number(datos.valor) === 1 && j.silencio === false) {
      aviso('No hay alarmas activas para silenciar', true);
    } else {
      aviso(j.ok ? 'Cambios aplicados' : (j.error || 'Error'), !j.ok);
    }
    refrescarEstado();
  } catch (e) { aviso('La estación no respondió', true); }
}

function pintar(e) {
  $('indice_confort').textContent = e.listo ? e.indice_confort : '--';
  const [txt, color] = ESTADOS[e.estado] || ['--', '#52606d'];
  $('estado').textContent = e.listo ? txt : 'Midiendo…';
  $('estado').style.background = e.listo ? color : '#52606d';
  $('temperatura').textContent = e.listo ? num(e.temperatura, 1) : '--';
  for (const k of ['luz', 'ruido', 'ruido_inst']) $(k).textContent = e.listo ? e[k] : '--';
  $('alarmas').innerHTML = ALARMAS.map(([k, t]) => `<span class="${e[k] ? 'on' : ''}">${t}: ${e[k] ? 'activa' : 'normal'}</span>`).join('');
  $('red').textContent = `${e.hora} · WiFi ${e.rssi} dBm · MQTT ${e.mqtt ? 'conectado' : 'desconectado'} · RTC ${e.rtc ? 'ok' : 'sin hora'}`;
  for (const b of $('vars').children) b.classList.toggle('activo', b.dataset.var === e.display);
  $('btn_silencio').textContent = e.silencio ? 'Reactivar buzzer' : 'Silenciar buzzer';
  const f = $('form_umbrales');
  if (e.luz_min_max != null) f.luz_min.max = e.luz_min_max;
  // El formulario solo se rellena cuando cambian los umbrales de la estación
  // (al cargar o por una RPC), para no borrar lo que el usuario está escribiendo.
  const actuales = CAMPOS_UMBRAL.map(k => e[k]).join();
  if (actuales !== umbralesVistos) {
    for (const k of CAMPOS_UMBRAL) f[k].value = e[k];
    umbralesVistos = actuales;
  }
}

// Líneas de referencia de cada gráfico: umbrales vigentes y límites del índice.
// Mantener sincronizado con tipos.h, alarmas.cpp y config.h (las claves y límites deben coincidir con el firmware).
function referencias(k) {
  if (!est) return [];
  return {temperatura:[est.temp_min, est.temp_max], luz:[est.luz_min], ruido:[est.ruido_max], indice:[est.indice_aceptable, est.indice_confortable]}[k];
}

function dibujar(s) {
  const cv = $('g_' + s.k), dpr = window.devicePixelRatio || 1;
  const w = cv.clientWidth, h = cv.clientHeight;
  cv.width = w * dpr; cv.height = h * dpr;
  const g = cv.getContext('2d');
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.clearRect(0, 0, w, h);
  const datos = hist ? hist[s.k] : [], total = hist ? hist.max : 120, refs = referencias(s.k);
  let min = s.min, max = s.max;
  if (min === undefined) {
    const v = datos.filter(x => x != null).concat(refs);
    min = v.length ? Math.floor(Math.min(...v) - 1) : 15;
    max = v.length ? Math.ceil(Math.max(...v) + 1) : 30;
  }
  const izq = 30, der = 4, arr = 6, aba = 16;
  const X = i => izq + (w - izq - der) * i / Math.max(total - 1, 1);
  const Y = v => arr + (h - arr - aba) * (1 - (v - min) / (max - min));
  g.font = '11px system-ui,sans-serif'; g.fillStyle = '#52606d';
  g.textAlign = 'right'; g.fillText(max, izq - 4, arr + 8); g.fillText(min, izq - 4, h - aba);
  g.textAlign = 'left'; g.fillText(hist ? `-${Math.round(total * hist.periodo_s / 60)} min` : '', izq, h - 2);
  g.textAlign = 'right'; g.fillText('ahora', w - der, h - 2);
  g.strokeStyle = '#d9dee4'; g.lineWidth = 1; g.strokeRect(izq, arr, w - izq - der, h - arr - aba);
  g.setLineDash([4, 3]); g.strokeStyle = '#9aa5b1';
  for (const r of refs) { g.beginPath(); g.moveTo(izq, Y(r)); g.lineTo(w - der, Y(r)); g.stroke(); }
  g.setLineDash([]); g.strokeStyle = s.c; g.lineWidth = 2; g.beginPath();
  let trazando = false;
  const desfase = total - datos.length;   // la muestra más reciente queda en el borde derecho
  datos.forEach((v, i) => {
    if (v == null) { trazando = false; return; }
    const x = X(desfase + i), y = Y(Math.min(max, Math.max(min, v)));
    trazando ? g.lineTo(x, y) : g.moveTo(x, y);
    trazando = true;
  });
  g.stroke();
}

function dibujarTodo() { SERIES.forEach(dibujar); }

async function refrescarEstado() {
  try {
    est = await (await fetch('/api/estado', {cache:'no-store'})).json();
    pintar(est);
  } catch (e) { $('red').textContent = 'Sin conexión con la estación'; }
}

async function refrescarHistorial() {
  try {
    hist = await (await fetch('/api/historial', {cache:'no-store'})).json();
    $('titulo_hist').textContent = `Últimos ${Math.round(hist.max * hist.periodo_s / 60)} minutos`;
    dibujarTodo();
  } catch (e) {}
}

$('vars').onclick = e => { const v = e.target.dataset.var; if (v) enviar('/api/display', {var: v}); };
$('btn_silencio').onclick = () => enviar('/api/silencio', {valor: est && est.silencio ? 0 : 1});
$('form_umbrales').onsubmit = e => { e.preventDefault(); enviar('/api/umbrales', Object.fromEntries(new FormData(e.target))); };
window.addEventListener('resize', dibujarTodo);

refrescarEstado().then(refrescarHistorial);
setInterval(refrescarEstado, 2000);
setInterval(refrescarHistorial, 10000);
</script></body></html>)html";
