#!/bin/sh

SLCC=./build/slcc
OPT_FLAGS="-opt -emit-lir -emit-cfg"
NOOPT_FLAGS="-emit-lir -emit-cfg"
TEST_DIR=./tests
LIB_OPT="$TEST_DIR"/out/opt/testlib.s
LIB_NOOPT="$TEST_DIR"/out/noopt/testlib.s
PASS=0
FAIL=0
LINK_OPT="-z noexecstack -fno-pie -no-pie -g"

FAILED_TESTS=""

mkdir -p "$TEST_DIR"/out/opt "$TEST_DIR"/out/noopt

# ANSI color
GREEN="\033[1;32m"
RED="\033[1;31m"
YELLOW="\033[1;33m"
RESET="\033[0m"

# 対象テストの収集（引数なしなら全件、ありなら指定パスのみ）
TARGETS=""
if [ "$#" -gt 0 ]; then
    for arg in "$@"; do
        norm="${arg#./}"
        norm="${norm#tests/}"
        case "$norm" in
            *.c) candidate="$TEST_DIR/$norm" ;;
            *)   candidate="$TEST_DIR/${norm}.c" ;;
        esac

        if [ -f "$candidate" ]; then
            TARGETS="$TARGETS $candidate"
        else
            printf "[${RED}ERROR${RESET}] Test not found: %s (looked for %s)\n" "$arg" "$candidate" >&2
            exit 1
        fi
    done
else
    TARGETS=$(find "$TEST_DIR" -name "*.c" | sort)
fi

$SLCC $OPT_FLAGS "$TEST_DIR"/testlib.c > "$LIB_OPT" || exit 1
$SLCC $NOOPT_FLAGS "$TEST_DIR"/testlib.c > "$LIB_NOOPT" || exit 1

# 1モード分のコンパイル・リンク・実行・比較
# 戻り値: 0=成功, 失敗時は標準出力に理由を返す
run_mode() {
    mode="$1"       # opt | noopt
    flags="$2"
    lib_s="$3"
    file="$4"
    rel_dir="$5"
    base="$6"
    expected="$7"

    out_dir="$TEST_DIR/out/$mode/$rel_dir"
    mkdir -p "$out_dir"

    asm="$out_dir/${base}.s"
    exe="$out_dir/${base}.out"
    out_txt="$out_dir/${base}.out.txt"

    $SLCC $flags "$file" > "$asm"
    if [ $? -ne 0 ]; then
        printf "%s:compile error" "$mode"
        return 1
    fi

    # dot -> svg（最適化ありのみ生成したい場合は if [ "$mode" = "opt" ] で囲む）
    if [ "$mode" = "opt" ]; then
        file_dir=$(dirname "$file")
        for dot_file in "$file_dir/${base}"*.dot; do
            if [ -f "$dot_file" ]; then
                dot -Tsvg "$dot_file" -o "${dot_file%.dot}.svg"
            fi
        done
    fi

    gcc $LINK_OPT -o "$exe" "$asm" "$lib_s"
    if [ $? -ne 0 ]; then
        printf "%s:asm or link error" "$mode"
        return 1
    fi

    if [ -f "$expected" ]; then
        "$exe" > "$out_txt" 2>&1
    else
        "$exe" >/dev/null 2>&1
    fi
    result=$?

    if [ "$result" -ne 0 ]; then
        printf "%s:runtime error" "$mode"
        return 1
    fi

    if [ -f "$expected" ]; then
        if ! diff -q "$expected" "$out_txt" > /dev/null 2>&1; then
            printf "%s:output mismatch" "$mode"
            return 1
        fi
    fi

    return 0
}

for file in $TARGETS; do
    # skip testlib.c
    [ "$(basename "$file")" = "testlib.c" ] && continue

    rel_dir=$(dirname "${file#$TEST_DIR/}")
    rel_path=${file#"$TEST_DIR"/}
    base=$(basename "$file" .c)
    expected="${file%.c}.expected"

    opt_err=$(run_mode "opt" "$OPT_FLAGS" "$LIB_OPT" "$file" "$rel_dir" "$base" "$expected")
    opt_rc=$?

    noopt_err=$(run_mode "noopt" "$NOOPT_FLAGS" "$LIB_NOOPT" "$file" "$rel_dir" "$base" "$expected")
    noopt_rc=$?

    if [ "$opt_rc" -eq 0 ] && [ "$noopt_rc" -eq 0 ]; then
        if [ -f "$expected" ]; then
            printf "[${GREEN}PASS${RESET}] %s (opt & noopt output matched)\n" "$rel_path"
        else
            printf "[${GREEN}PASS${RESET}] %s (opt & noopt)\n" "$rel_path"
        fi
        PASS=$((PASS+1))
    else
        reasons=""
        [ -n "$opt_err" ] && reasons="$opt_err"
        if [ -n "$noopt_err" ]; then
            [ -n "$reasons" ] && reasons="$reasons, $noopt_err" || reasons="$noopt_err"
        fi
        printf "[${RED}FAIL${RESET}] %s (%s)\n" "$rel_path" "$reasons"
        FAIL=$((FAIL+1))
        if [ -z "$FAILED_TESTS" ]; then
            FAILED_TESTS=" - $rel_path ($reasons)"
        else
            FAILED_TESTS="$FAILED_TESTS\n - $rel_path ($reasons)"
        fi
    fi
done

echo "======================"
printf "${GREEN}PASS${RESET}: %d\n" "$PASS"
printf "${RED}FAIL${RESET}: %d\n" "$FAIL"
if [ -z "$FAILED_TESTS" ]; then
    printf "${GREEN}All tests are passed (opt & noopt)!${RESET}\n"
else
    printf "${YELLOW}Some tests are failed:${RESET}\n"
    printf "$FAILED_TESTS\n"
    exit 1
fi
