#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
src=Arduino/GIGA_SPI_MASTER_TEST
for test in pc_main timing_test mixed_timing_test ethernet_stress_test ethernet_outage_test write_test; do
    modules=(master_buffer protocol scheduler master_fsm)
    case "$test" in
        pc_main) modules+=(simulation);;
        write_test) modules=(master_buffer protocol write_transaction);;
        *) modules+=(host_manager host_protocol);;
    esac
    files=()
    for m in "${modules[@]}"; do files+=("$src/$m.cpp"); done
    c++ -std=c++17 -O2 -I OBC_PC_TEST -I "$src" "OBC_PC_TEST/$test.cpp" "${files[@]}" -o "$d/$test"
    "$d/$test" 50 > "$d/$test.log"
    printf '%s  ' "$test"
    tail -1 "$d/$test.log"
done
