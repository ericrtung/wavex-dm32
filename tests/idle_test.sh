#!/bin/sh
# Settings > Display & sound > When idle (needs build/sim).
sim=${SIM:-build/sim}; fails=0
nav="t:200 open:998 down down down ok down down down"
image=$(mktemp "${TMPDIR:-/tmp}/wavex-idle-test.XXXXXX") || exit 1
trap 'rm -f "$image"' EXIT HUP INT TERM
run() { SIM_FLASH=/nonexistent SIM_POKE="$1" "$sim" "$2" "$image"; }
check() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got $2, want $3"; fails=$((fails+1)); fi; }
check "default is Dim" "$(run "" "idle")" "0:Dim:saved=0:dark=0:wake=0|"
check "restored Dim + signal" "$(run "v0=0,x254=5,x209=1" "idle")" "1:Dim + signal:saved=1:dark=0:wake=1|"
check "restored Dark" "$(run "v0=0,x254=5,x209=2" "idle")" "2:Dark:saved=2:dark=1:wake=0|"
check "restored Dark + signal" "$(run "v0=0,x254=5,x209=3" "idle")" "3:Dark + signal:saved=3:dark=1:wake=1|"
check "select and wrap" "$(run "v0=0,x254=5,x209=2" "$nav ok idle ok idle p1 idle")" \
	"3:Dark + signal:saved=3:dark=1:wake=1|0:Dim:saved=0:dark=0:wake=0|3:Dark + signal:saved=3:dark=1:wake=1|"
check "brightness change keeps Dark + signal" "$(run "v0=0,x254=5,x209=3" "$nav up up ok idle")" \
	"3:Dark + signal:saved=3:dark=1:wake=1|"
[ "$fails" = 0 ] && echo "idle_test: all passed" || { echo "idle_test: $fails failed"; exit 1; }
