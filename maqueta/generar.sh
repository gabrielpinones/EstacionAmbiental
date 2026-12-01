#!/usr/bin/env bash
# Regenera vistas PNG, plantillas SVG y el PDF carta 1:1 desde maqueta_aula.scad.
# Requiere: openscad, rsvg-convert (librsvg), qpdf.
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p vistas plantillas
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT

png() { openscad -o "vistas/$1.png" --imgsize=1400,1000 --colorscheme=Tomorrow "${@:2}" maqueta_aula.scad; }
png iso    --camera=130,95,75,55,0,25,620
png frente --camera=130,-500,80,130,95,80 --viewall --autocenter
png atras  --camera=130,520,330,130,95,40

hojas=(base pizarra muro_ventana muro_ntc muebles)
pdfs=()
for h in "${hojas[@]}"; do
  openscad -o "plantillas/$h.svg" -D "vista=\"$h\"" maqueta_aula.scad
  read -r w alto < <(sed -nE 's/.*width="([0-9.]+)mm" height="([0-9.]+)mm".*/\1 \2/p' "plantillas/$h.svg")
  izq=$(awk -v w="$w" 'BEGIN{print (279.4 - w) / 2}')
  sup=$(awk -v a="$alto" 'BEGIN{print (215.9 - a) / 2}')
  rsvg-convert -f pdf --page-width=279.4mm --page-height=215.9mm \
    --left="${izq}mm" --top="${sup}mm" -o "$tmp/$h.pdf" "plantillas/$h.svg"
  pdfs+=("$tmp/$h.pdf")
done
qpdf --empty --pages "${pdfs[@]}" -- plantillas/plantillas_carta.pdf
