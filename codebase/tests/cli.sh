#!/bin/sh
set -eu

program=$1

expect_valid() {
    expected=$1
    shift
    output=$("$program" -c "$@")
    if ! printf '%s\n' "$output" | grep -Eq "$expected"; then
        printf 'Unexpected output for %s\n%s\n' "$*" "$output" >&2
        exit 1
    fi
}

expect_invalid() {
    expected=$1
    shift
    if output=$("$program" "$@" 2>&1); then
        printf 'Expected rejection for %s\n' "$*" >&2
        exit 1
    fi
    if ! printf '%s\n' "$output" | grep -Fq -- "$expected"; then
        printf 'Unexpected error for %s\n%s\n' "$*" "$output" >&2
        exit 1
    fi
}

expect_valid '^Usage: ' -h
expect_valid 'n=4 D=1 q=8 p=priority t=10 S=[0-9]+$'
expect_valid 'n=1 D=0 q=1 p=fifo t=1 S=0$' -n 1 -D 0 -q 1 -p fifo -t 1 -S 0
expect_valid 'n=8 D=2 q=32 p=rr t=600 S=18446744073709551615$' \
    -n8 -D2 -q32 -p rr -t600 -S 18446744073709551615
expect_invalid '-n expects an integer from 1 to 8' -n 0
expect_invalid '-n expects an integer from 1 to 8' -n 9
expect_invalid '-D expects an integer from 0 to 2' -D -1
expect_invalid '-D expects an integer from 0 to 2' -D 3
expect_invalid '-q expects an integer from 1 to 32' -q 0
expect_invalid '-q expects an integer from 1 to 32' -q 33
expect_invalid '-t expects an integer from 1 to 600' -t 0
expect_invalid '-t expects an integer from 1 to 600' -t 601
expect_invalid '-q expects an integer' -q 2x
expect_invalid '-n expects an integer' -n ''
expect_invalid '-t expects an integer' -t ' 2'
expect_invalid '-p expects fifo, priority or rr' -p unknown
expect_invalid '-S expects a seed' -S 18446744073709551616
expect_invalid '-S expects a seed' -S -1
expect_invalid 'Option -n requires a value' -n
expect_invalid 'Unknown option: -x' -x
expect_invalid 'Unexpected argument' extra
expect_invalid 'Unexpected argument' -- -h

printf 'CLI tests passed.\n'
