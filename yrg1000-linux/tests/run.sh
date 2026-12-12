#!/usr/bin/env bash
set -u

BIN="build/yrg-inspect"
FIX="tests/fixtures"
fail=0
total=0

run_case() {
    local name=$1 want_rc=$2 dump=$3 want_text=$4
    local out rc
    total=$((total + 1))
    out=$("$BIN" "$dump" 2>&1)
    rc=$?
    if [[ $rc -ne $want_rc ]]; then
        printf 'FAIL %s: exit %d, expected %d\n' "$name" "$rc" "$want_rc"
        fail=$((fail + 1))
        return
    fi
    if ! grep -qF "$want_text" <<<"$out"; then
        printf 'FAIL %s: missing text: %s\n' "$name" "$want_text"
        fail=$((fail + 1))
        return
    fi
    printf 'ok   %s\n' "$name"
}

[[ -x $BIN ]] || { printf 'build first: make\n' >&2; exit 1; }

run_case "class-compliant MIDI" 0 "$FIX/synthetic-class-compliant.txt" \
    "CLASS-COMPLIANT MIDI"
run_case "vendor interface" 2 "$FIX/synthetic-vendor-interface.txt" \
    "VENDOR-SPECIFIC INTERFACE PRESENT"
run_case "no MIDI interface" 3 "$FIX/synthetic-storage-mode.txt" \
    "NO MIDI INTERFACE FOUND"

total=$((total + 1))
if "$BIN" --json "$FIX/synthetic-class-compliant.txt" | grep -q '"id": "1209:0001"'; then
    printf 'ok   json output\n'
else
    printf 'FAIL json output\n'
    fail=$((fail + 1))
fi

total=$((total + 1))
if cat "$FIX/synthetic-class-compliant.txt" | "$BIN" - | grep -q "CLASS-COMPLIANT MIDI"; then
    printf 'ok   stdin input\n'
else
    printf 'FAIL stdin input\n'
    fail=$((fail + 1))
fi

printf '\n%d/%d passed\n' "$((total - fail))" "$total"
[[ $fail -eq 0 ]]
