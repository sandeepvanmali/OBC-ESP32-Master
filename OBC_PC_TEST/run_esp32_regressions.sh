#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."

mkdir -p .build/desktop .build/tmp
export TMPDIR="$PWD/.build/tmp"
compiler=${CXX:-c++}
legacy=Arduino/GIGA_SPI_MASTER_TEST
mirror=Arduino/ESP32_SPI_MASTER/src

build() {
    local core=$1 output=$2 source=$3
    shift 3
    local modules=() module
    for module in "$@"; do
        modules+=("$core/$module.cpp")
    done
    "$compiler" -std=c++17 -O2 -I OBC_PC_TEST -I "$core" \
        "OBC_PC_TEST/$source.cpp" "${modules[@]}" -o ".build/desktop/$output"
}

run() {
    local target=$1
    shift
    ".build/desktop/$target" "$@" > ".build/desktop/$target.log"
    printf '%s  ' "$target"
    tail -n 1 ".build/desktop/$target.log"
}

core_modules=(master_buffer protocol scheduler master_fsm)
host_modules=(host_manager host_protocol)

build "$legacy" giga-pc_main pc_main "${core_modules[@]}" simulation
run giga-pc_main
build "$mirror" esp32-pc_main pc_main "${core_modules[@]}" simulation
run esp32-pc_main

for target in timing_test mixed_timing_test ethernet_stress_test ethernet_outage_test; do
    build "$legacy" "$target" "$target" "${core_modules[@]}" "${host_modules[@]}"
    run "$target" 50
done

for target in write_test reliability_test recovery_test; do
    build "$legacy" "$target" "$target" master_buffer protocol write_transaction reliable_transaction
    run "$target"
done

build "$mirror" esp32_transport_test esp32_transport_test \
    master_buffer protocol simulation spi_transaction "${host_modules[@]}"
run esp32_transport_test

PYTHONDONTWRITEBYTECODE=1 python3 OBC_HOST_PC/serial_receiver_test.py
