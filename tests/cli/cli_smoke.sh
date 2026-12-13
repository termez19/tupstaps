#!/bin/sh
# Smoke test of tupstaps-cli.
#  (a) beat --demo kitchen --seed 1 twice: every file is the same byte for byte; the wav is 24 bit mono and exactly the loop long;
#      render-state of the saved session gives the same sound; a wav made by the cli can be read back; the generator is the JS one
#  (b) exact comparison with the prototype: beat --raw-f32 <kitchen at 48000 from build-golden> --no-quantize --seed <seed of the
#      scenario> gives the style, the bpm, the kit, the kit seed and the number of random calls of the first step of the golden
#      session "fresh-kitchen-1" (ref/docs/session.md); analyze gives the same slices
#  (c) a bad flag gives the exit code 2, bad input data gives 3
# Usage: sh tests/cli/cli_smoke.sh <path to tupstaps-cli> [<build-golden dir>]
CLI="$1"
GOLDEN="${2:-}"
[ -n "$CLI" ] && [ -x "$CLI" ] || { echo "usage: cli_smoke.sh <tupstaps-cli> [<build-golden>]"; exit 2; }
command -v jq > /dev/null 2>&1 || { echo "cli_smoke: jq is needed"; exit 2; }
TMP=$(mktemp -d "${TMPDIR:-/tmp}/zz_cli_smoke.XXXXXX") || exit 2
trap 'rm -rf "$TMP"' EXIT

fails=0
fail() { echo "FAIL: $*"; fails=$((fails + 1)); }

# code <expected exit code> <what> <cli arguments...>
code() {
    want="$1"; what="$2"; shift 2
    "$CLI" "$@" > "$TMP/stdout" 2> "$TMP/stderr"
    got=$?
    [ "$got" -eq "$want" ] || fail "$what: exit code $got, wanted $want"
}

# ---- version -------------------------------------------------------------------------------------------------------
"$CLI" --version > "$TMP/stdout" 2> "$TMP/stderr"
[ $? -eq 0 ] || fail "--version: exit code is not 0"
grep -q '^tupstaps-cli ' "$TMP/stdout" || fail "--version: output has no name"

# ---- rng: the first numbers of mulberry32 with seed 1, as the JS prototype gives them (%.17g) -----------------------
"$CLI" rng --seed 1 --n 3 > "$TMP/rng" 2> "$TMP/stderr" || fail "rng: exit code is not 0"
printf '0.62707394058816135\n0.0027357211802154779\n0.52744703995995224\n' > "$TMP/rng.want"
cmp -s "$TMP/rng" "$TMP/rng.want" || fail "rng --seed 1: the numbers are not those of the prototype"

# ---- (a) the same beat twice ---------------------------------------------------------------------------------------
"$CLI" beat --demo kitchen --seed 1 --out "$TMP/a1" > "$TMP/sum1.json" 2> "$TMP/stderr" || fail "beat run 1: exit code is not 0"
"$CLI" beat --demo kitchen --seed 1 --out "$TMP/a2" > "$TMP/sum2.json" 2> "$TMP/stderr" || fail "beat run 2: exit code is not 0"
if diff -r "$TMP/a1" "$TMP/a2" > /dev/null 2>&1; then :; else fail "beat run 1 and 2: the files are not the same byte for byte"; fi
cmp -s "$TMP/sum1.json" "$TMP/sum2.json" || fail "beat run 1 and 2: the printed summary is not the same"
cmp -s "$TMP/sum1.json" "$TMP/a1/summary.json" || fail "summary.json is not what was printed"
nfiles=$(find "$TMP/a1" -type f | wc -l | tr -d ' ')
[ "$nfiles" -ge 10 ] || fail "beat: only $nfiles files written (wav, stems, kit, mid, summary, session expected)"

WAV=$(jq -r '.files[0]' "$TMP/a1/summary.json")
LOOP=$(jq -r '.loopSamples' "$TMP/a1/summary.json")
case "$WAV" in *.wav) ;; *) fail "summary.json: the first file is not the wav ($WAV)" ;; esac
hdr() { od -An -tu"$1" -j"$2" -N"$1" "$TMP/a1/$WAV" | tr -d ' '; }
[ "$(hdr 2 22)" = 1 ] || fail "wav: not mono"
[ "$(hdr 4 24)" = 48000 ] || fail "wav: not 48000 Hz"
[ "$(hdr 2 34)" = 24 ] || fail "wav: not 24 bit"
[ "$(hdr 4 40)" = $((LOOP * 3)) ] || fail "wav: the data is not the length of the loop ($LOOP samples)"
size=$(wc -c < "$TMP/a1/$WAV" | tr -d ' ')
[ "$size" -eq $((44 + LOOP * 3)) ] || fail "wav: file size $size, wanted $((44 + LOOP * 3))"
[ "$(jq -r '.hits' "$TMP/a1/summary.json")" -gt 0 ] || fail "summary.json: no hits"
for k in style bpm kit hits; do
    jq -e "has(\"$k\")" "$TMP/a1/summary.json" > /dev/null || fail "summary.json: no $k"
done

# a different seed gives a different beat
"$CLI" beat --demo kitchen --seed 2 --out "$TMP/a3" > /dev/null 2>&1 || fail "beat seed 2: exit code is not 0"
cmp -s "$TMP/a1/$WAV" "$TMP/a3/$WAV" && fail "seed 1 and seed 2 give the same wav"
# the junk drawer demo and the options
"$CLI" beat --demo "junk drawer" --seed 3 --style drill --bpm 100 --bars 2 > "$TMP/jd.json" 2> "$TMP/stderr" || fail "beat junk drawer: exit code is not 0"
[ "$(jq -r '[.style, .bpm, .bars] | join(" ")' "$TMP/jd.json")" = "drill 100 2" ] || fail "beat --style --bpm --bars: not applied"

# render-state of the saved session: the same sound (summary.json differs only in the random call count)
"$CLI" render-state --state "$TMP/a1/session.json" --demo kitchen --out "$TMP/a4" > /dev/null 2> "$TMP/stderr" || fail "render-state: exit code is not 0"
if diff -r -x summary.json "$TMP/a1" "$TMP/a4" > /dev/null 2>&1; then :; else fail "render-state: not the same files as the beat it was saved from"; fi
[ "$(jq -c 'del(.randCalls)' "$TMP/a1/summary.json")" = "$(jq -c 'del(.randCalls)' "$TMP/a4/summary.json")" ] || fail "render-state: summary differs"

# the wav of the beat read back as a source (the wav reader), analyze and beat
"$CLI" analyze --in "$TMP/a1/$WAV" > "$TMP/an.json" 2> "$TMP/stderr" || fail "analyze --in wav: exit code is not 0"
[ "$(jq -r '.slices | length' "$TMP/an.json")" -gt 0 ] || fail "analyze --in wav: no slices"
[ "$(jq -r '.length' "$TMP/an.json")" = "$LOOP" ] || fail "analyze --in wav: the length is not the length of the wav"
"$CLI" beat --in "$TMP/a1/$WAV" --seed 5 > "$TMP/inbeat.json" 2> "$TMP/stderr" || fail "beat --in wav: exit code is not 0"
[ "$(jq -r '.hits' "$TMP/inbeat.json")" -gt 0 ] || fail "beat --in wav: no hits"

# ---- (b) exact comparison with the prototype -----------------------------------------------------------------------
RAW="$GOLDEN/src.kitchen.48000.f32"
REF="$GOLDEN/session.fresh-kitchen-1.json"
INP="$GOLDEN/session.fresh-kitchen-1.input.json"
if [ -z "$GOLDEN" ] || [ ! -f "$RAW" ] || [ ! -f "$REF" ] || [ ! -f "$INP" ]; then
    echo "SKIP cli_smoke (b): no golden data for fresh-kitchen-1 in '$GOLDEN'"
else
    SEED=$(jq -r '.seed' "$INP")
    "$CLI" beat --raw-f32 "$RAW" --no-quantize --seed "$SEED" > "$TMP/raw.json" 2> "$TMP/stderr" || fail "beat --raw-f32: exit code is not 0"
    step='.steps[0]'
    for pair in "style:.S.style" "bpm:.S.bpm" "bars:.S.bars" "swing:.S.swing" "kit:.kit" "kitSeed:.kitSeed" "randCalls:.randCalls" "rhythm bpm:.src.srcRhythm.bpm" "rhythm fit:.src.srcRhythm.fit" "slices:(.src.slices | length)"; do
        what="${pair%%:*}"; path="${pair#*:}"
        want=$(jq -c "$step | $path" "$REF")
        case "$what" in
            style) have=$(jq -c '.style' "$TMP/raw.json") ;;
            bpm) have=$(jq -c '.bpm' "$TMP/raw.json") ;;
            bars) have=$(jq -c '.bars' "$TMP/raw.json") ;;
            swing) have=$(jq -c '.swing' "$TMP/raw.json") ;;
            kit) have=$(jq -c '.kit' "$TMP/raw.json") ;;
            kitSeed) have=$(jq -c '.kitSeed' "$TMP/raw.json") ;;
            randCalls) have=$(jq -c '.randCalls' "$TMP/raw.json") ;;
            "rhythm bpm") have=$(jq -c '.rhythm.bpm' "$TMP/raw.json") ;;
            "rhythm fit") have=$(jq -c '.rhythm.fit' "$TMP/raw.json") ;;
            slices) have=$(jq -c '.slices' "$TMP/raw.json") ;;
        esac
        [ "$want" = "$have" ] || fail "prototype: $what is $have, the golden session has $want"
    done
    # the same slices (id, start, end, class) from analyze
    "$CLI" analyze --raw-f32 "$RAW" --no-quantize > "$TMP/raw-an.json" 2> "$TMP/stderr" || fail "analyze --raw-f32: exit code is not 0"
    have=$(jq -c '[.slices[] | [.id, .start, .end, .auto]]' "$TMP/raw-an.json")
    want=$(jq -c "$step.src.slices | [.[] | [.id, .start, .end, .auto]]" "$REF")
    [ "$have" = "$want" ] || fail "prototype: analyze gives other slices than the golden session"
fi

# ---- (c) exit codes ------------------------------------------------------------------------------------------------
code 2 "no command"
code 2 "unknown command" nonsense
code 2 "unknown flag" --bogus
code 2 "unknown flag of beat" beat --demo kitchen --bogus 1
code 2 "beat without a source" beat
code 2 "beat with two sources" beat --demo kitchen --in x.wav
code 2 "unknown demo" beat --demo nothing
code 2 "unknown style" beat --demo kitchen --style nothing
code 2 "bars 3" beat --demo kitchen --bars 3
code 2 "bpm 1000" beat --demo kitchen --bpm 1000
code 2 "seed -1" beat --demo kitchen --seed -1
code 2 "flag without value" beat --demo
code 2 "rng without n" rng --seed 1
code 2 "analyze sens 2" analyze --demo kitchen --sens 2
code 2 "render-state without state" render-state --demo kitchen
code 2 "render-state without source" render-state --state "$TMP/a1/session.json"
code 3 "missing wav" beat --in "$TMP/nothing.wav"
printf 'this is not a wav file' > "$TMP/junk.wav"
code 3 "junk wav" beat --in "$TMP/junk.wav"
code 3 "junk wav (analyze)" analyze --in "$TMP/junk.wav"
head -c 30 "$TMP/a1/$WAV" > "$TMP/cut.wav"
code 3 "wav cut short" analyze --in "$TMP/cut.wav"
head -c 44 "$TMP/a1/$WAV" > "$TMP/empty.wav"
code 3 "wav without samples" beat --in "$TMP/empty.wav"
grep -q . "$TMP/stderr" || fail "an input error prints no text"
printf 'abc' > "$TMP/odd.f32"
code 3 "raw file of a wrong size" beat --raw-f32 "$TMP/odd.f32"
printf '{"S": 1}' > "$TMP/bad-state.json"
code 3 "bad state" render-state --state "$TMP/bad-state.json" --demo kitchen
printf 'not json' > "$TMP/junk-state.json"
code 3 "state that is not json" render-state --state "$TMP/junk-state.json" --demo kitchen
code 3 "missing state" render-state --state "$TMP/nothing.json" --demo kitchen

if [ "$fails" -ne 0 ]; then echo "cli_smoke: $fails failure(s)"; exit 1; fi
echo "cli_smoke: ok"
