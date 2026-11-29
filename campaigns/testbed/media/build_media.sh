#!/bin/bash
# Build the testbed's cutscenes and radio calls from the voice lines
# (voice/<id>.wav, see voice.ps1) and stock game art, into a game directory:
#
#   data/movies/tb_intro.mpg   campaign intro (group PreVideo), full screen
#   data/movies/tb_brief.mpg   briefing narration (group Video), mission selection
#   data/movies/tb_radioN.mpg  radio calls (objective PlayBIK), comms window
#   data/sound/tb_radioN.wav   their sound, which the comms window plays
#
# Movies are MPEG-1 + MP2, as scripts/build_gamedata.sh makes the stock ones
# (pl_mpeg plays them; code/mc2movie.cpp). Images are stand-ins built from
# stock art; swap in real art by replacing the slide images below.
#
# usage: campaigns/testbed/media/build_media.sh --src-data DIR --game-dir DIR [--keep DIR]
#   --keep DIR   also keep the intermediate slides and audio there (to look at)
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SRC_DATA=""; GAME_DIR=""; KEEP=""
while [ $# -gt 0 ]; do
    case "$1" in
        --src-data) SRC_DATA="$2"; shift 2 ;;
        --game-dir) GAME_DIR="$2"; shift 2 ;;
        --keep)     KEEP="$2"; shift 2 ;;
        -h|--help)  sed -n '2,/^set/p' "$0" | sed '$d'; exit 0 ;;
        *) echo "build_media: unknown option $1" >&2; exit 2 ;;
    esac
done
[ -d "$SRC_DATA/art" ] || { echo "build_media: no art/ in --src-data '$SRC_DATA'" >&2; exit 2; }
[ -d "$GAME_DIR/data" ] || { echo "build_media: no data/ in --game-dir '$GAME_DIR'" >&2; exit 2; }
for t in ffmpeg ffprobe magick; do command -v $t >/dev/null || { echo "build_media: needs $t" >&2; exit 2; }; done

W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
V="$HERE/voice"
ART="$SRC_DATA/art"; TEX="$SRC_DATA/textures"; MOV="$SRC_DATA/movies"
FONT=$(fc-match -f '%{file}' 'DejaVu Sans:bold')
MOVIES="$GAME_DIR/data/movies"; SOUND="$GAME_DIR/data/sound"
mkdir -p "$MOVIES" "$SOUND"
FPS=24

# the spoken text of a line, for its caption
text_of() { sed -n "s/^$1 *| *[A-Za-z]* *| *//p" "$HERE/lines.txt"; }
dur_of()  { ffprobe -v error -show_entries format=duration -of csv=p=0 "$1"; }

# Map world position to the 1280 px color map: the map spans -6400..6400
# (mc2_01's [Terrain] TerrainMinX/MinY), 10 world units a pixel, y up.
px() { echo $(( ($1 + 6400) / 10 )); }
py() { echo $(( (6400 - $1) / 10 )); }

#---------------------------------------------------------------- audio
# narration: clean, 44.1 kHz mono, a short silence after each line
narr() { ffmpeg -v error -y -i "$V/$1.wav" -af "aresample=44100,apad=pad_dur=0.6" -ac 1 "$W/$1.a.wav"; }
# radio: band-limited, compressed, a hiss bed and a squelch at each end;
# $2 = pitch factor (a second voice from the same speaker)
radio() {
    local id="$1" pitch="${2:-1.0}" d
    d=$(awk "BEGIN{print $(dur_of "$V/$id.wav") / $pitch + 0.6}")
    ffmpeg -v error -y -i "$V/$id.wav" \
        -f lavfi -i "anoisesrc=color=white:amplitude=0.25:duration=0.12:sample_rate=44100" \
        -f lavfi -i "anoisesrc=color=pink:amplitude=0.02:sample_rate=44100" \
        -f lavfi -i "anoisesrc=color=white:amplitude=0.25:duration=0.15:sample_rate=44100" \
        -filter_complex "[0]asetrate=16000*$pitch,aresample=44100,highpass=f=350,lowpass=f=3000,acompressor=threshold=0.1:ratio=6:makeup=3,volume=1.4[v];\
[1]highpass=f=1500[s1];[3]highpass=f=1500[s2];\
[s1][v][s2]concat=n=3:v=0:a=1[c];[2]atrim=0:$d,highpass=f=400,lowpass=f=4000[bed];\
[c][bed]amix=inputs=2:duration=first:normalize=0,apad=pad_dur=0.3[out]" \
        -map "[out]" -ac 1 "$W/$id.a.wav"
}

#---------------------------------------------------------------- video
# kenburns IMG OUT SECONDS WxH Z0 Z1 CX0 CY0 CX1 CY1 [CAPTIONFILE]
# A still, zoomed from Z0 to Z1 while its centre moves from (CX0,CY0) to
# (CX1,CY1) (fractions of the image), captioned along the bottom.
kenburns() {
    local img="$1" out="$2" secs="$3" size="$4" z0="$5" z1="$6" cx0="$7" cy0="$8" cx1="$9" cy1="${10}" cap="${11:-}"
    local w=${size%x*} h=${size#*x} n
    n=$(awk "BEGIN{print int($secs*$FPS+0.5)}")
    local zp="zoompan=z='$z0+($z1-$z0)*on/$n':x='iw*($cx0+($cx1-$cx0)*on/$n)-iw/zoom/2':y='ih*($cy0+($cy1-$cy0)*on/$n)-ih/zoom/2':d=$n:s=${size}:fps=$FPS"
    local vf="scale=$((w*4)):$((h*4)):force_original_aspect_ratio=increase,crop=$((w*4)):$((h*4)),$zp"
    local fade="fade=t=in:st=0:d=0.3,fade=t=out:st=$(awk "BEGIN{print $secs-0.3}"):d=0.3,format=yuv420p"
    if [ -n "$cap" ]; then
        # the caption is an image (ffmpeg 8's drawtext draws each line break
        # as a box glyph), laid over the bottom
        local fs=$(( h/18 < w/32 ? h/18 : w/32 )) png="${cap%.txt}.png"
        magick -background 'rgba(0,0,0,0.55)' -fill white -font "$FONT" -pointsize "$fs" \
            -interline-spacing 3 label:"$(cat "$cap")" -bordercolor 'rgba(0,0,0,0.55)' -border 8 "$png"
        ffmpeg -v error -y -loop 1 -i "$img" -loop 1 -i "$png" \
            -filter_complex "[0]$vf[bg];[bg][1]overlay=(W-w)/2:H-h-$((h/14)):shortest=1,$fade" \
            -frames:v "$n" -r $FPS "$out"
    else
        ffmpeg -v error -y -loop 1 -i "$img" -vf "$vf,$fade" -frames:v "$n" -r $FPS "$out"
    fi
}

# a line's caption, wrapped
caption() { text_of "$1" | fold -s -w "${2:-52}" | sed 's/ *$//' > "$W/$1.txt"; echo "$W/$1.txt"; }

# join video segments and their audio, then encode as the stock movies are
mpg() {
    local out="$1"; shift
    local i=0 in=() f=""
    for id in "$@"; do in+=(-i "$W/$id.v.mp4" -i "$W/$id.a.wav"); f="$f[$((i*2)):v][$((i*2+1)):a]"; i=$((i+1)); done
    ffmpeg -v error -y "${in[@]}" -filter_complex "${f}concat=n=$i:v=1:a=1[v][a]" -map "[v]" -map "[a]" \
        -c:v mpeg1video -q:v 2 -c:a mp2 -b:a 224k -ar 44100 -ac 1 -r $FPS -f mpeg "$out"
}

#---------------------------------------------------------------- slides
MAP="$W/map.png"
magick "$TEX/mc2_01.burnin.tga" "$MAP"
DROP_X=$(px 2496); DROP_Y=$(py -1941); AIR_X=$(px 3136); AIR_Y=$(py -789)
HANG_X=$(px 3221); HANG_Y=$(py -277); GRD_X=$(px 4010); GRD_Y=$(py 362)
NORTH_X=$(px 3349); NORTH_Y=$(py 1984)

# the briefing map: drop point, nav marker, hangar, guards; the relief force
# only as a question mark to the north
magick "$MAP" -modulate 85,80 \
    -fill none -strokewidth 3 \
    -stroke '#40ff60' -draw "circle $DROP_X,$DROP_Y $((DROP_X+10)),$DROP_Y" \
    -stroke '#40c0ff' -draw "circle $AIR_X,$AIR_Y $((AIR_X+26)),$AIR_Y" \
    -stroke '#ff4040' -draw "rectangle $((HANG_X-8)),$((HANG_Y-6)) $((HANG_X+8)),$((HANG_Y+6))" \
    -stroke '#ff4040' -draw "circle $GRD_X,$GRD_Y $((GRD_X+6)),$GRD_Y" \
    -stroke '#ffb040' -fill '#ffb040' -font "$FONT" -pointsize 60 -strokewidth 1 \
    -draw "text $((NORTH_X-15)),$((NORTH_Y+20)) '?'" "$W/brief_map.png"
# fractions of the map for the camera
f() { awk "BEGIN{print $1/1280}"; }

# intro: the planet, then the map, then the lance (mech-lab schematics)
magick "$ART/mcl_cm_op1_1.tga" -background black -flatten "$W/planet.png"
# (white line art on black: map black to black and white to the display
# green, then centre the strip on a 16:9 canvas)
magick \( "$ART/mcl_mc_werewolf_a.tga" "$ART/mcl_mc_werewolf_b.tga" +append \) \
       \( "$ART/mcl_mc_bushwacker_a.tga" "$ART/mcl_mc_bushwacker_b.tga" +append \) +append \
       -background black -flatten -colorspace gray +level-colors black,'#50ff90' \
       -gravity center -extent 1024x576 "$W/lance.png"

# radio cards: the pilot's portrait (stock 76x54 in a 128x128 file), a name,
# scan lines
card() {
    local pilot="$1" name="$2" out="$3"
    magick -size 512x288 xc:'#081008' \
        \( "$MOV/$pilot.tga" -crop 76x54+0+0 +repage -filter Lanczos -resize 266x189 \) -geometry +36+50 -composite \
        -fill '#40ff60' -font "$FONT" -pointsize 30 -annotate +320+110 "$name" \
        -pointsize 15 -annotate +320+145 "LANCE CHANNEL" \
        \( -size 512x288 pattern:horizontal2 -fuzz 10% -transparent white -channel A -evaluate multiply 0.3 +channel \) -composite \
        -stroke '#40ff60' -strokewidth 4 -fill none -draw "rectangle 2,2 509,285" "$out"
}
card flash "FLASH" "$W/card_flash.png"
card chopper "CHOPPER" "$W/card_chopper.png"

#---------------------------------------------------------------- build
for id in intro1 intro2 intro3 brief1 brief2 brief3; do narr $id; done
radio radio1; radio radio2 0.88; radio radio3

secs() { dur_of "$W/$1.a.wav"; }
kenburns "$W/planet.png" "$W/intro1.v.mp4" "$(secs intro1)" 640x360 1.0 1.25 0.5 0.5 0.55 0.45 "$(caption intro1)"
kenburns "$MAP"          "$W/intro2.v.mp4" "$(secs intro2)" 640x360 1.4 2.6 0.5 0.5 "$(f $AIR_X)" "$(f $AIR_Y)" "$(caption intro2)"
kenburns "$W/lance.png"  "$W/intro3.v.mp4" "$(secs intro3)" 640x360 1.5 1.7 0.5 0.55 0.5 0.55 "$(caption intro3)"
mpg "$MOVIES/tb_intro.mpg" intro1 intro2 intro3

kenburns "$W/brief_map.png" "$W/brief1.v.mp4" "$(secs brief1)" 512x512 2.2 2.6 "$(f $DROP_X)" "$(f $DROP_Y)" "$(f $AIR_X)" "$(f $AIR_Y)" "$(caption brief1 44)"
kenburns "$W/brief_map.png" "$W/brief2.v.mp4" "$(secs brief2)" 512x512 3.2 4.0 "$(f $AIR_X)" "$(f $AIR_Y)" "$(f $HANG_X)" "$(f $HANG_Y)" "$(caption brief2 44)"
kenburns "$W/brief_map.png" "$W/brief3.v.mp4" "$(secs brief3)" 512x512 2.6 2.0 "$(f $HANG_X)" "$(f $HANG_Y)" "$(f $NORTH_X)" "$(f $NORTH_Y)" "$(caption brief3 44)"
mpg "$MOVIES/tb_brief.mpg" brief1 brief2 brief3

i=1
for r in "radio1 flash" "radio2 chopper" "radio3 flash"; do
    set -- $r
    kenburns "$W/card_$2.png" "$W/$1.v.mp4" "$(secs $1)" 256x144 1.0 1.06 0.5 0.5 0.5 0.5
    mpg "$MOVIES/tb_radio$i.mpg" "$1"
    # the comms window plays data/sound/<movie name>.wav, as stock does
    ffmpeg -v error -y -i "$W/$1.a.wav" -ar 22050 -ac 1 -c:a pcm_s16le "$SOUND/tb_radio$i.wav"
    i=$((i+1))
done

if [ -n "$KEEP" ]; then mkdir -p "$KEEP"; cp "$W"/*.png "$W"/*.a.wav "$KEEP"/; fi
for m in tb_intro tb_brief tb_radio1 tb_radio2 tb_radio3; do
    echo "$m.mpg $(dur_of "$MOVIES/$m.mpg" | cut -c1-5)s $(stat -c %s "$MOVIES/$m.mpg") bytes"
done
