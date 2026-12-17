#!/usr/bin/env bash
# Clean A/B test: does siso v1.5.8 keep header deps when ninja output paths are
# absolute versus relative to the exec root? Runs under the same nsjail flags
# that Android's soong_ui uses.
set -eu
T=/mnt/boot28/cleanroom/android17-full
NJ=$T/prebuilts/build-tools/linux-x86/bin/nsjail
SISO=$T/prebuilts/siso/linux-x86/siso
BASE=${SISO_AB_DIR:?set SISO_AB_DIR to an empty scratch directory}
mode=${1:-}
case "$mode" in
  abs|rel) ;;
  *) echo "Usage: $0 abs|rel" >&2; exit 2 ;;
esac
R=$BASE/$mode
mkdir -p -- "$BASE"
mkdir -- "$R" || { echo "Use a new scratch directory" >&2; exit 1; }
mkdir -p "$R/src" "$R/build/config/siso" "$R/out" "$R/logs"
printf '#include "a.h"\nint main(){return A;}\n' > "$R/src/m.c"
printf '#include "a.h"\nint n(){return A;}\n' > "$R/src/n.c"
printf '#define A 0\n' > "$R/src/a.h"
cat > "$R/build/config/siso/main.star" <<'EOF'
load("@builtin//struct.star", "module")
def __init(ctx):
    return module("config", step_config = "{}", filegroups = {}, handlers = {})
init = __init
EOF
if [ "$mode" = abs ]; then O="$R/out"; else O=out; fi
cat > "$R/out/build.ninja" <<EOF
builddir = $O
rule g.cc.cc
  command = gcc -MMD -MF \$out.d -c \$in -o \$out
  depfile = \$out.d
  deps = gcc
build $O/m.o: g.cc.cc src/m.c
build $O/n.o: g.cc.cc src/n.c
build all: phony $O/m.o $O/n.o
EOF
run() {
  sleep 1.5
  "$NJ" -x "$SISO" -H android-build --cwd "$R" -t 0 -e --proc_rw -u nobody -g nobody \
    --rlimit_as soft --rlimit_core soft --rlimit_cpu soft --rlimit_fsize soft \
    --rlimit_nofile soft --nice_level 5 -R / -B /tmp -B "$R" --disable_clone_newcgroup -q -- \
    "$SISO" --log_dir "$R/logs" ninja -d keepdepfile -d keeprsp --local_jobs 2 \
    --log_dir "$R/logs" all -f "$R/out/build.ninja" > "$R/logs/run.txt" 2>&1
  printf '%-28s %s | deps log %s bytes\n' "$1" \
    "$(grep -oE 'Build (Succeeded|Failure): [0-9]+ (steps|done)' "$R/logs/run.txt" | tail -1)" \
    "$(stat -c %s "$R/out/.siso_deps" 2>/dev/null || echo none)"
}
echo "== mode=$mode (output paths: $O)"
run "1 first build (2 expected)"
run "2 no change (0 expected)"
printf '#define A 1\n' > "$R/src/a.h"
run "3 header edited (2 expected)"
run "4 no change (0 expected)"
