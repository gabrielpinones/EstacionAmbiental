// Maqueta del aula, Proyecto 4 Estación Ambiental. Unidades: mm.
// Ejes: x ancho (izquierda a derecha visto desde el frente abierto),
// y fondo (frente abierto en y=0), z alto.
// vista: "3d" | "base" | "pizarra" | "muro_ventana" | "muro_ntc" | "muebles"
vista = "3d";

t = 3;                  // cartón corrugado
ancho = 260;            // base y muro pizarra: cada pieza cabe en hoja carta (≤ 260 × 190)
fondo = 190;
fondo_aula = 110;       // del frente abierto a la cara interior del muro pizarra
alto = 150;
prof_modulo = 12;       // PCB + componentes, sobresale del muro
ranura = [16, 8];       // pasacables tras cada módulo
linea = 0.5;            // trazo de las plantillas

mod = [60, 30];         // peor caso de módulo del kit
matriz = [60, 45];      // una matriz 8x8 mide ~32 mm por lado: no cabe en 30
largo_pizarra = ancho - 2*t;

// Rectángulos [u, v, ancho, alto] en coordenadas de cada muro,
// mirado desde dentro del aula, origen abajo a la izquierda.
pizarra_dibujo = [10, 35, 120, 90];
en_pizarra = [
  ["SONIDO",     [ 40, 90, mod.x,    mod.y]],
  ["MATRIZ 8x8", [140, 80, matriz.x, matriz.y]],
  ["TM1650",     [140, 35, mod.x,    mod.y]],
  ["SEMAFORO",   [210, 85, mod.y,    mod.x]],
  ["RGB 6812",   [210, 15, mod.y,    mod.x]],
];

// Muro ventana (izquierdo): u = y
vano = [25, 55, 70, 55];
en_ventana = [["FOTORRESIST.", [30, 20, mod.x, mod.y]]];
entrada_bahia_ventana = [150, 5, ranura.x, ranura.y];

// Muro NTC (derecho): u = fondo - y
en_ntc = [["NTC", [100, 55, mod.x, mod.y]]];
boton_exterior = ["BOTON (cara exterior)", [120, 10, mod.x, mod.y]];
entrada_bahia_ntc = [fondo - 166, 5, ranura.x, ranura.y];

// Bahía técnica tras la pizarra, abierta atrás y arriba: [x, y, ancho, fondo, alto]
bahia = [
  ["ESP32 + EXPANSION", [ 85, 116, 90, 70, 25]],
  ["DS1307",            [ 15, 120, 30, 60, 12]],
  ["BUZZER",            [215, 120, 30, 60, 12]],
];

alto_pupitre = 20;
pupitre = [30, 20];
pupitres = [for (x = [25, 70, 115], y = [15, 50]) [x, y]];
alto_escritorio = 25;
escritorio = [60, 80, 50, 25];

function solapa(a, b) = a[0] < b[0] + b[2] && b[0] < a[0] + a[2]
                     && a[1] < b[1] + b[3] && b[1] < a[1] + a[3];
function dentro(r, L, H) = r[0] >= 0 && r[1] >= 0 && r[0] + r[2] <= L && r[1] + r[3] <= H;
function sin_choques(lista) =
  len([for (i = [0:len(lista)-1], j = [0:len(lista)-1])
       if (i < j && solapa(lista[i], lista[j])) 1]) == 0;

assert(ancho <= 260 && fondo <= 190, "la base no cabe en hoja carta");
assert(sin_choques([for (m = en_pizarra) m[1]]), "módulos superpuestos en el muro pizarra");
for (m = en_pizarra) assert(dentro(m[1], largo_pizarra, alto), str(m[0], " fuera del muro pizarra"));
for (m = en_ventana) {
  assert(dentro(m[1], fondo_aula, alto), str(m[0], " fuera del aula"));
  assert(!solapa(m[1], vano), str(m[0], " tapa la ventana"));
}
for (m = concat(en_ntc, [boton_exterior]))
  assert(dentro(m[1], fondo, alto) && m[1][0] >= fondo - fondo_aula, str(m[0], " fuera del aula"));
assert(entrada_bahia_ventana[0] > fondo_aula + t, "entrada a la bahía fuera de la bahía");
assert(entrada_bahia_ntc[0] + ranura.x < fondo - fondo_aula - t, "entrada a la bahía fuera de la bahía");
assert(sin_choques([for (b = bahia) [b[1][0], b[1][1], b[1][2], b[1][3]]]), "componentes superpuestos en la bahía");
for (b = bahia) assert(b[1][1] >= fondo_aula + t && b[1][1] + b[1][3] <= fondo
                       && b[1][0] >= t && b[1][0] + b[1][2] <= ancho - t,
                       str(b[0], " fuera de la bahía"));

// ---------- 2D ----------
// Plantillas: línea punteada + tijera = recortar; esquinas en L = solo marca.
module rect(r) translate([r[0], r[1]]) square([r[2], r[3]]);
function ranura_rect(r) = [r[0] + (r[2] - ranura.x)/2, r[1] + 4, ranura.x, ranura.y];

huecos_pizarra = [for (m = en_pizarra) ranura_rect(m[1])];
huecos_ventana = concat([vano], [for (m = en_ventana) ranura_rect(m[1])], [entrada_bahia_ventana]);
huecos_ntc = concat([for (m = en_ntc) ranura_rect(m[1])], [entrada_bahia_ntc]);

module muro_2d(largo, huecos) difference() {
  square([largo, alto]);
  for (h = huecos) rect(h);
}
module muro_pizarra_2d() muro_2d(largo_pizarra, huecos_pizarra);
module muro_ventana_2d() muro_2d(fondo, huecos_ventana);
module muro_ntc_2d() muro_2d(fondo, huecos_ntc);

guion = 4;
hueco = 2;
// Guiones repartidos para que ambos extremos del segmento queden marcados.
module segmento(a, b) {
  L = norm(b - a);
  k = max(2, floor((L + hueco) / (guion + hueco)));
  d = min(guion, (L - (k - 1) * hueco) / k);
  for (i = [0:k-1]) let(s = i * (L - d) / (k - 1))
    hull() {
      translate(a + (b - a) * s / L) square(linea, center = true);
      translate(a + (b - a) * (s + d) / L) square(linea, center = true);
    }
}
module rect_punteado(r) {
  e = [[r[0], r[1]], [r[0] + r[2], r[1]], [r[0] + r[2], r[1] + r[3]], [r[0], r[1] + r[3]]];
  for (i = [0:3]) segmento(e[i], e[(i + 1) % 4]);
}
module tijera() {
  for (m = [0, 1]) mirror([0, m]) {
    translate([-4, 2.2]) difference() { circle(1.8, $fn = 24); circle(1.0, $fn = 24); }
    hull() { translate([-2.4, 1.4]) circle(0.4, $fn = 12); translate([5, -1.2]) circle(0.15, $fn = 8); }
  }
}
module tijera_junto(r) translate([r[0] - 8, r[1] + r[3]/2]) tijera();
// Contorno de una pieza rectangular con sus huecos; la tijera interrumpe el borde inferior.
module corte(tam, huecos = [], tijera_borde = true) {
  difference() {
    union() {
      rect_punteado([0, 0, tam.x, tam.y]);
      for (h = huecos) rect_punteado(h);
    }
    if (tijera_borde) translate([tam.x/2, 0]) square([14, 6], center = true);
  }
  if (tijera_borde) translate([tam.x/2, 0]) tijera();
  for (h = huecos) tijera_junto(h);
}

module esquinas(r, k = 6) for (i = [0, 1], j = [0, 1])
  translate([r[0] + i*r[2], r[1] + j*r[3]]) mirror([i, 0]) mirror([0, j]) {
    square([k, linea]);
    square([linea, k]);
  }
module marca(nombre, r) {
  esquinas(r);
  translate([r[0] + r[2]/2, r[1] + r[3]/2])
    text(nombre, size = min(3.5, r[2]/len(nombre)*1.4), halign = "center", valign = "center");
}
module escala(p) translate(p) {
  square([50, linea]);
  square([linea, 4]);
  translate([50 - linea, 0]) square([linea, 4]);
  translate([25, 2]) text("50 mm", size = 3, halign = "center");
}
module rotulo(p, s) translate(p) text(s, size = 4);
module leyenda(p) translate(p) {
  translate([0, 11]) {
    segmento([0, 0], [16, 0]);
    translate([22, 0]) tijera();
    translate([32, 0]) text("recortar (linea punteada)", size = 3.5, valign = "center");
  }
  esquinas([0, -3, 16, 6]);
  translate([32, 0]) text("solo marca: no recortar", size = 3.5, valign = "center");
}

module hoja_pizarra() {
  corte([largo_pizarra, alto], huecos_pizarra);
  marca("PIZARRA", pizarra_dibujo);
  for (m = en_pizarra) marca(m[0], m[1]);
  rotulo([12, 138], "MURO PIZARRA - cara interior - carton 3 mm - imprimir al 100%");
  leyenda([70, 12]);
  escala([12, 10]);
}
module hoja_ventana() {
  corte([fondo, alto], huecos_ventana);
  for (m = en_ventana) marca(m[0], m[1]);
  rotulo([8, 138], "MURO VENTANA (izq.) - cara interior");
  rotulo([fondo_aula + t + 4, 120], "BAHIA");
  rotulo([fondo_aula + t + 4, 22], "entrada cables");
  leyenda([100, 80]);
  escala([110, 60]);
}
module hoja_ntc() {
  corte([fondo, alto], huecos_ntc);
  for (m = en_ntc) marca(m[0], m[1]);
  marca(boton_exterior[0], boton_exterior[1]);
  rotulo([8, 138], "MURO NTC (der.) - cara interior");
  rotulo([8, 120], "BAHIA");
  rotulo([8, 22], "entrada cables");
  leyenda([8, 70]);
  escala([110, 100]);
}
module hoja_base() {
  corte([ancho, fondo]);
  marca("MURO PIZARRA", [t, fondo_aula, largo_pizarra, t]);
  for (b = bahia) marca(b[0], [b[1][0], b[1][1], b[1][2], b[1][3]]);
  for (p = pupitres) esquinas([p.x, p.y, pupitre.x, pupitre.y]);
  marca("PROFESOR", escritorio);
  rotulo([155, 90], "BASE - frente abierto abajo");
  leyenda([155, 65]);
  escala([195, 8]);
}
module pieza(p, tam) translate(p) corte(tam, tijera_borde = false);
module hoja_muebles() {
  for (i = [0:5]) pieza([5 + i * 35, 160], pupitre);
  for (i = [0:11]) pieza([5 + (i % 6) * 35, 130 - floor(i / 6) * 25], [pupitre.y, alto_pupitre - t]);
  pieza([5, 75], [escritorio[2], escritorio[3]]);
  for (i = [0, 1]) pieza([65 + i * 35, 75], [escritorio[3], alto_escritorio - t]);
  rotulo([5, 60], "MUEBLES: 6 cubiertas 30x20, 12 patas 20x17,");
  rotulo([5, 52], "escritorio 50x25 + 2 patas 25x22");
  leyenda([80, 25]);
  escala([5, 30]);
}

// ---------- 3D ----------
module en_muro_pizarra() translate([t, fondo_aula + t, t]) rotate([90, 0, 0]) children();
module en_muro_ventana() translate([0, 0, t]) rotate([90, 0, 90]) children();
module en_muro_ntc() translate([ancho, fondo, t]) rotate([90, 0, -90]) children();

module modulo_3d(r, exterior = false)
  translate([0, 0, exterior ? -prof_modulo : t]) linear_extrude(prof_modulo) rect(r);

module mueble(x, y, w, d, h) {
  translate([x, y, t + h - t]) cube([w, d, t]);
  for (dx = [0, w - t]) translate([x + dx, y, t]) cube([t, d, h - t]);
}

module maqueta_3d() {
  carton = "BurlyWood";
  color(carton) cube([ancho, fondo, t]);
  color(carton) en_muro_pizarra() linear_extrude(t) muro_pizarra_2d();
  color(carton) en_muro_ventana() linear_extrude(t) muro_ventana_2d();
  color(carton) en_muro_ntc() linear_extrude(t) muro_ntc_2d();
  color("DarkSlateGray") en_muro_pizarra() translate([0, 0, t]) linear_extrude(0.5) rect(pizarra_dibujo);

  color("SteelBlue") en_muro_pizarra() for (m = en_pizarra) modulo_3d(m[1]);
  color("SteelBlue") en_muro_ventana() for (m = en_ventana) modulo_3d(m[1]);
  color("SteelBlue") en_muro_ntc() for (m = en_ntc) modulo_3d(m[1]);
  color("OrangeRed") en_muro_ntc() modulo_3d(boton_exterior[1], exterior = true);
  color("SeaGreen") for (b = bahia) translate([b[1][0], b[1][1], t]) cube([b[1][2], b[1][3], b[1][4]]);

  color("Sienna") {
    for (p = pupitres) mueble(p.x, p.y, pupitre.x, pupitre.y, alto_pupitre);
    mueble(escritorio[0], escritorio[1], escritorio[2], escritorio[3], alto_escritorio);
  }
}

if (vista == "3d") maqueta_3d();
else if (vista == "base") hoja_base();
else if (vista == "pizarra") hoja_pizarra();
else if (vista == "muro_ventana") hoja_ventana();
else if (vista == "muro_ntc") hoja_ntc();
else if (vista == "muebles") hoja_muebles();
