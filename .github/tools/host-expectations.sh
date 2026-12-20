#!/usr/bin/env bash
# The host's own answers to the questions of the host contract (docs/design.md),
# as `NAME=value' lines for $GITHUB_ENV: tests/platform_test.cpp holds a native
# build and an image to them, so the two forms answer alike (0.4.19).
#
#   OS_EXPECT_PROCESSORS  the processors this program may run on: `nproc' (the
#                         affinity mask) bounded by the control groups' quota on
#                         Linux; `hw.activecpu' on macOS; the system's count on
#                         Windows
#   OS_EXPECT_MEMORY      the most the environment lets a program use: MemTotal
#                         or the least `memory.max' / `memory.high' of the group
#                         and its ancestors on Linux; `hw.memsize' on macOS
#                         (Windows: not stated; both forms ask the same call)
set -u
case "$(uname -s)" in
Linux)
    cpus=$(env -u OMP_NUM_THREADS -u OMP_THREAD_LIMIT nproc)
    mem=$(awk '/^MemTotal:/ { printf "%d", $2 * 1024 }' /proc/meminfo)
    group=$(sed -n 's/^0:://p' /proc/self/cgroup)
    d="/sys/fs/cgroup${group%/}"
    while :; do
        for f in memory.max memory.high; do
            v=$(cat "$d/$f" 2>/dev/null || echo max)
            [ "$v" != max ] && [ "$v" -lt "$mem" ] && mem=$v
        done
        if [ -r "$d/cpu.max" ] && read -r q p < "$d/cpu.max" && [ "$q" != max ]; then
            c=$(( (q + p - 1) / p )); [ "$c" -lt "$cpus" ] && cpus=$c
        fi
        [ "$d" = /sys/fs/cgroup ] && break
        d=${d%/*}
    done
    echo "OS_EXPECT_PROCESSORS=$cpus"
    echo "OS_EXPECT_MEMORY=$mem"
    ;;
Darwin)
    echo "OS_EXPECT_PROCESSORS=$(sysctl -n hw.activecpu)"
    echo "OS_EXPECT_MEMORY=$(sysctl -n hw.memsize)"
    ;;
MINGW*|MSYS*|CYGWIN*)
    echo "OS_EXPECT_PROCESSORS=${NUMBER_OF_PROCESSORS}"
    ;;
esac
