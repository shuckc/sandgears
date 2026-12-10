#!/usr/bin/env bash
# Design checks: everything must compile without warnings or assertion failures, no two parts may
# interfere in the assembled positions (at several carriage positions), and every printed part must fit
# the bed. Usage: scripts/check.sh   (run from the repository root; `make check` does this)
# CHECK_EXTRA='-D name=value ...' is passed to every OpenSCAD run, for trying a change.
set -u
OPENSCAD=${OPENSCAD:-openscad}
JOBS=${JOBS:-4}
EXTRA=${CHECK_EXTRA:-}
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# name|T|RHO (RHO blank = the mesh position)
CLASH=(
  "base / motors|1|"
  "bracket / motors|2|"
  "top plate / lifted motor|3|"
  "bearing seat / bearing|4|"
  "top plate / centre pinion|5|"
  "ring gear / bearing|6|"
  "ring gear / pinion|7|"
  "ring gear / top plate|8|"
  "centre pinion / carriage rack (meshed)|9|"
  "arm / carriage at mesh position|10|"
  "arm / carriage at reach 0|10|0"
  "arm / carriage at max reach|10|MAX"
  "ring gear / carriage at mesh position|11|"
  "ring gear / carriage at max reach|11|MAX"
  "top plate / carriage at reach 0|12|0"
  "arm / ring gear|13|"
  "arm / centre pinion|14|"
  "base / bracket|15|"
  "magnet / carriage pocket|16|"
  "pinion / bracket|17|"
  "pinion / motors|18|"
  "bearing / motors|19|"
  "ring gear / motors|20|"
  "bracket / top plate|21|"
  "base / ring gear|22|"
  "top plate / bearing|23|"
  "ring gear / bearing seat|24|"
  "bracket / bearing seat|25|"
  "top plate / bearing seat|26|"
  "bearing seat / motors|27|"
  "bearing seat / carriage at reach 0|28|0"
  "switch / carriage, arm at -90, reach 0|29|0"
  "switch / carriage, arm at -90, over-run|29|-8"
  "switch / carriage, arm at +90, reach 0|30|0"
  "switch and cone / centre pinion, reach 0|31|0"
  "switch and cone / arm, reach 0|32|0"
  "switch and cone / top plate, reach 0|33|0"
  "switch and cone / bearing seat, reach 0|34|0"
  "switch and cone / lifted motor, reach 0|35|0"
  "magnet / centre pinion, reach 0|36|0"
  "switch and cone / lifted motor, over-run|35|-15"
)

# read a config value through OpenSCAD, so the checks follow config.scad
cfg() {
  printf 'include <%s/config.scad>\necho(%s);\n' "$PWD" "$1" > "$TMP/cfg.scad"
  $OPENSCAD $EXTRA -o "$TMP/cfg.echo" "$TMP/cfg.scad" >/dev/null 2>&1
  sed -n 's/^ECHO: //p' "$TMP/cfg.echo" | head -1
}
rho_max=$(cfg rho_max)

run_clash() {
  local spec=$1 idx=$2
  IFS='|' read -r name t rho <<<"$spec"
  local args=(-D "T=$t")
  [ "$rho" = MAX ] && rho=$rho_max
  [ -n "$rho" ] && args+=(-D "RHO=$rho")
  local out
  out=$($OPENSCAD $EXTRA "${args[@]}" -o "$TMP/c$idx.stl" checks/clash.scad 2>&1)
  if grep -qE "ERROR|WARNING" <<<"$out"; then
    echo "FAIL  $name  (OpenSCAD error)"; grep -E "ERROR|WARNING" <<<"$out" | head -3
  elif grep -q "object is empty" <<<"$out"; then
    echo "PASS  $name"
  else
    echo "FAIL  $name  (parts interfere)"
  fi
}
export -f run_clash
export OPENSCAD EXTRA TMP rho_max

fail=0
echo "== compile (warnings and assertions)"
for f in assembly.scad print_layout.scad placed.scad parts/*.scad; do
  out=$($OPENSCAD $EXTRA -o "$TMP/x.echo" --export-format echo "$f" 2>&1)
  if grep -qE "ERROR|WARNING" <<<"$out"; then
    echo "FAIL  $f"; grep -E "ERROR|WARNING" <<<"$out" | head -3; fail=1
  else
    echo "PASS  $f"
  fi
done

echo "== interference"
res=$(for i in "${!CLASH[@]}"; do printf '%s\0%s\0' "${CLASH[$i]}" "$i"; done |
      xargs -0 -n 2 -P "$JOBS" bash -c 'run_clash "$0" "$1"')
echo "$res" | sort -s -k1,1
grep -q '^FAIL' <<<"$res" && fail=1

echo "== bed fit"
bed=$(cfg bed)
for stl in stl/*.stl; do
  case $stl in *print_layout*) continue ;; esac
  python3 - "$stl" "$bed" <<'P' || fail=1
import sys
path, bed = sys.argv[1], float(sys.argv[2])
lo = [1e9] * 3; hi = [-1e9] * 3
for line in open(path):
    t = line.split()
    if t and t[0] == "vertex":
        for i in range(3):
            v = float(t[i + 1]); lo[i] = min(lo[i], v); hi[i] = max(hi[i], v)
x, y, z = (hi[i] - lo[i] for i in range(3))
ok = x <= bed and y <= bed and z <= bed
print(("PASS  " if ok else "FAIL  ") + f"{path}  {x:.0f} x {y:.0f} x {z:.0f} mm (bed {bed:.0f})")
sys.exit(0 if ok else 1)
P
done

[ $fail -eq 0 ] && echo "ALL CHECKS PASSED" || echo "CHECKS FAILED"
exit $fail
