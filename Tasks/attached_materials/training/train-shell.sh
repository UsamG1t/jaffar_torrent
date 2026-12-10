#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 2 || ( $1 != 8 && $1 != 9 ) ]]; then
    printf 'Usage: bash %s {8|9} ./solution\n' "$0" >&2
    exit 2
fi

task=$1
solution=$(realpath -- "$2")
[[ -f $solution && -x $solution ]] || {
    printf '%s: expected an executable file\n' "$solution" >&2
    exit 2
}

work=$(mktemp -d)
trap 'rm -rf -- "$work"' EXIT

cat >"$work/probe" <<'PROBE'
#!/usr/bin/env bash
role=${0##*/}
printf '%s %s\n' "$$" "$PPID" >"$TRAIN_TRACE/$role"

case $role in
    cmd[123])
        [[ $# == 0 ]] || exit 90
        printf '%s stdout\n' "$role"
        printf '%s stderr\n' "$role" >&2
        status=TRAIN_STATUS_${role#cmd}
        exit "${!status}"
        ;;
    feed)
        [[ $# == 0 ]] || exit 90
        exec cat
        ;;
    filter)
        [[ $# == 1 ]] || exit 90
        grep -F -- "$1"
        status=$?
        : >"$TRAIN_TRACE/filter.done"
        exit "$status"
        ;;
    finish)
        [[ $# == 1 && -f $TRAIN_TRACE/filter.done ]] || exit 90
        printf '%s\n' "$1"
        printf 'finish stderr\n' >&2
        exit "$TRAIN_FINAL_STATUS"
        ;;
esac
PROBE
chmod +x "$work/probe"
for role in cmd1 cmd2 cmd3 feed filter finish; do
    ln -s probe "$work/$role"
done

fail()
{
    printf '%s: %s\n' "$case_name" "$*" >&2
    exit 1
}

run_solution()
{
    export TRAIN_TRACE
    TRAIN_TRACE=$(mktemp -d "$work/trace.XXXXXX")
    run_status=0
    timeout 10s bash -c '
        printf "%s\n" "$$" >"$TRAIN_TRACE/main"
        exec "$@"
    ' runner "$solution" "$@" </dev/null >"$work/stdout" 2>"$work/stderr" || run_status=$?
    [[ $run_status == "$expected_status" ]] ||
        fail "expected exit $expected_status, got $run_status"
    main_pid=$(cat "$TRAIN_TRACE/main")
}

check_group()
{
    local case_name=$1 expected_status=$2
    export TRAIN_STATUS_1=$3 TRAIN_STATUS_2=$4 TRAIN_STATUS_3=$5
    shift 5
    local logfile="$work/error log"
    local role pid ppid

    printf 'existing stderr\n' >"$logfile"
    run_solution "$work/cmd1" "$work/cmd2" "$work/cmd3" "$logfile"

    {
        for role in "$@"; do
            printf '%s stdout\n' "$role"
        done
    } >"$work/expected.out"
    {
        printf 'existing stderr\n'
        for role in "$@"; do
            printf '%s stderr\n' "$role"
        done
    } >"$work/expected.log"
    diff -u "$work/expected.out" "$work/stdout" || fail "unexpected stdout"
    diff -u "$work/expected.log" "$logfile" || fail "unexpected contents of the stderr log"
    [[ ! -s $work/stderr ]] || fail "stderr escaped the group redirection"

    for role in "$@"; do
        read -r pid ppid <"$TRAIN_TRACE/$role" || fail "missing process trace for $role"
        [[ $pid == "$main_pid" || $ppid == "$main_pid" ]] ||
            fail "$role ran under an extra group process"
    done
}

check_pipeline()
{
    local case_name=$1 pattern=$2 expected_status=$3
    export TRAIN_FINAL_STATUS=$expected_status
    local input="$work/input file" output="$work/output file"
    local final_arg='Success with spaces'
    local feed_pid feed_ppid filter_pid filter_ppid final_pid final_ppid

    {
        printf 'hello world\n'
        awk 'BEGIN {
            for (i = 0; i < 25000; ++i)
                print "skip this line: 0123456789abcdefghijklmnopqrstuvwxyz"
        }'
        printf 'again: hello world\n'
    } >"$input"
    printf 'old output\n' >"$output"

    run_solution "$work/feed" "$work/filter" "$work/finish" \
                 "$input" "$output" "$pattern" "$final_arg"
    if [[ $pattern == 'hello world' ]]; then
        printf 'hello world\nagain: hello world\n'
    fi >"$work/expected.out"
    printf '%s\n' "$final_arg" >>"$work/expected.out"
    printf 'finish stderr\n' >"$work/expected.err"
    diff -u "$work/expected.out" "$output" || fail "unexpected contents of file2"
    diff -u "$work/expected.err" "$work/stderr" || fail "unexpected stderr"
    [[ ! -s $work/stdout ]] || fail "stdout escaped the group redirection"

    read -r feed_pid feed_ppid <"$TRAIN_TRACE/feed" || fail "missing process trace for cmd1"
    read -r filter_pid filter_ppid <"$TRAIN_TRACE/filter" || fail "missing process trace for cmd2"
    read -r final_pid final_ppid <"$TRAIN_TRACE/finish" || fail "missing process trace for cmd3"
    [[ $final_pid != "$main_pid" && $final_ppid == "$main_pid" &&
       $feed_ppid == "$final_pid" && $filter_ppid == "$final_pid" ]] ||
        fail "expected cmd3 below the solution, with cmd1 and cmd2 as its children"
}

if [[ $task == 8 ]]; then
    check_group 'cmd1 succeeds'             0 0 8 0 cmd1 cmd3
    check_group 'cmd2 succeeds'             0 6 0 0 cmd1 cmd2 cmd3
    check_group 'cmd1 and cmd2 fail'        7 6 7 0 cmd1 cmd2
    check_group 'cmd3 fails'                5 0 8 5 cmd1 cmd3
else
    check_pipeline 'matching lines' 'hello world' 0
    check_pipeline 'no matching lines' 'missing phrase' 4
fi

printf 'OK\n'
