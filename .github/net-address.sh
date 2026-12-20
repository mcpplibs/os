#!/usr/bin/env bash
# An address of this machine off the loopback, for tests/net_test.cpp: OS_NET_ADDRESS
# (IPv4) and OS_NET_ADDRESS_V6 (IPv6; a link-local one with its interface's index as the
# scope, where the machine has no other), appended to $GITHUB_ENV. Each is found with the
# system's own tools; finding none is a failure, since the test would not run that part.
set -euo pipefail

v4='' v6=''
case "$(uname -s)" in
Linux)
    v4=$(ip -o -4 addr show scope global | awk '{ split($4, a, "/"); print a[1]; exit }')
    v6=$(ip -o -6 addr show scope global | awk '$0 !~ /deprecated|tentative/ { split($4, a, "/"); print a[1]; exit }')
    if [ -z "$v6" ]; then
        v6=$(ip -o -6 addr show scope link | awk '$0 !~ /tentative/ { split($4, a, "/"); n = $1; sub(":", "", n); print a[1] "%" n; exit }')
    fi
    ;;
Darwin)
    interface=$(route -n get default 2> /dev/null | awk '/interface:/ { print $2 }')
    [ -n "$interface" ] || interface=en0
    v4=$(ipconfig getifaddr "$interface" || true)
    v6=$(ifconfig "$interface" | awk '/inet6 / && $2 !~ /^fe80/ && !/deprecated|tentative/ { print $2; exit }')
    if [ -z "$v6" ]; then
        local_address=$(ifconfig "$interface" | awk '/inet6 fe80/ { print $2; exit }')
        if [ -n "$local_address" ]; then
            index=$(python3 -c "import socket, sys; print(socket.if_nametoindex(sys.argv[1]))" "$interface")
            v6="${local_address%%%*}%$index"
        fi
    fi
    ;;
MINGW* | MSYS* | CYGWIN*)
    pick() {
        powershell -NoProfile -Command "Get-NetIPAddress -AddressFamily $1 -AddressState Preferred |
            Where-Object { \$_.InterfaceAlias -notmatch 'Loopback' -and \$_.IPAddress -notlike '169.254.*' } |
            Sort-Object { \$_.IPAddress -like 'fe80*' } | Select-Object -First 1 |
            ForEach-Object { if (\$_.IPAddress -like 'fe80*' -and \$_.IPAddress -notmatch '%') { \"\$(\$_.IPAddress)%\$(\$_.InterfaceIndex)\" } else { \$_.IPAddress } }" | tr -d '\r'
    }
    v4=$(pick IPv4)
    v6=$(pick IPv6)
    ;;
esac

[ -n "$v4" ] || { echo "::error::no IPv4 address off the loopback was found"; exit 1; }
[ -n "$v6" ] || { echo "::error::no IPv6 address off the loopback was found"; exit 1; }
echo "off the loopback: $v4 and $v6"
{ echo "OS_NET_ADDRESS=$v4"; echo "OS_NET_ADDRESS_V6=$v6"; } >> "${GITHUB_ENV:-/dev/stdout}"
