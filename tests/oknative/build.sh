#!/bin/sh
# Builds rrsim on the phone's online code: build.sh OUTPUT_DIR (Linux, gcc or clang)
set -e
root=$(cd "$(dirname "$0")/../.." && pwd); out=$1; mkdir -p "$out"; cd "$out"
enet="-DHAS_FCNTL=1 -DHAS_POLL=1 -DHAS_GETADDRINFO=1 -DHAS_GETNAMEINFO=1 -DHAS_INET_PTON=1 -DHAS_INET_NTOP=1 -DHAS_MSGHDR_FLAGS=1 -DHAS_SOCKLEN_T=1"
flags="-D_GNU_SOURCE -g -O1 $SANITIZE -Wall"
${CC:-cc} $flags $enet -I"$root/third_party/enet/include" -c "$root"/third_party/enet/*.c
${CC:-cc} $flags -DRRF_SIM -I"$root/src/online" -c "$root/third_party/okplay/rr_fix.c"
${CXX:-c++} $flags -Wextra -std=c++17 -I"$root/third_party/enet/include" -c "$root/src/online/oknative.cpp"
${CC:-cc} $flags -I"$root/tests/oknative" -c "$root/tests/oknative/rrsim.c"
${CXX:-c++} $SANITIZE -o rrsim ./*.o -lpthread
