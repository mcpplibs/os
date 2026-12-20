# TCP at any address (`mcpplibs.os.net`, 0.4.19)

2026-12-21. Until now `net` reached the loopback alone: `loopback_listener` at
127.0.0.1 and `connect_loopback`. A program that serves or reaches another
machine (an HTTP or WebSocket server a browser on the network opens, a peer of a
collaboration across machines) had no listener or connection at any other
address, though openkal.conn has had one since 0.27: a stream reaches a
`kal_endpoint` of four bytes (IPv4), sixteen (IPv6) or twenty (IPv6 with a scope
identifier), and `kal_conn_endpoint` reports a connection's own end and its
peer's. This module adds the addresses and the two calls over them; the
listener and the connection are `ipc`'s, so what reads, writes, waits and is
woken there does here, and `event`'s queue takes both as they are.

## What is added

| | |
| --- | --- |
| `address` | an IPv4 address, or an IPv6 address with its scope (an interface's index, for a link-local address); `v4`, `v6`, the loopbacks and the unspecified addresses of both; `parse` and `to_string`; `is_loopback`, `is_unspecified`, `is_link_local`, `is_v4_mapped`; ordered and compared |
| `endpoint` | an address and a port; `parse` (`192.0.2.1:80`, `[2001:db8::1]:80`, `[fe80::1%3]:80`) and `to_string` |
| `listen(endpoint)` | an `ipc::listener` at the endpoint; port 0 asks the system for one |
| `connect(endpoint)` | an `ipc::connection` to the endpoint |
| `local(listener)`, `local(connection)`, `peer(connection)` | where each end is (`kal_conn_endpoint`) |
| `ipv6()` | whether the environment reaches IPv6 addresses (`KAL_CONN_PROP_IPV6`) |
| `ipc::listener::adopt` | a listener openkal made elsewhere, as `connection::adopt` is for a connection |

`loopback_listener` and `connect_loopback` stay as they are; they are now
written over the same calls.

## Text

`parse` reads what an address is written as, and nothing else: an IPv4 address
in four decimal parts of at most three digits, each at most 255, with no leading
zero (`010` is octal to some readers and decimal to others, so it is refused
rather than guessed); an IPv6 address in RFC 4291's forms (section 2.2: eight
groups, `::` once, a last 32 bits in the IPv4 form), with an optional `%`
and a decimal scope. `to_string` writes RFC 5952's form: lower case, no leading
zero in a group, the longest run of two or more zero groups (the first of equal
runs) as `::`, an IPv4-mapped address as `::ffff:192.0.2.1`; the scope after `%`.
`to_string(parse(t))` is `t` for every text already in that form, and
`parse(to_string(a)) == a` for every address.

A scope is written as its number. A name (`%eth0`) is an interface's, and
openkal has no table of interfaces through which to look one up; it is refused
with `errc::invalid` and the context says so.

## Decisions, and what is not here

- **Numbers, not names.** There is no resolution of a host name: openkal has no
  resolver (no clause of SPEC 7 answers a name with addresses), and this package
  stands on openkal alone. A caller passes an address it was given or found.
  Restart condition: an openkal interface that resolves a name.
- **One address per listener.** Whether a listener at `::` also takes IPv4 peers
  is the system's default (Linux and macOS: yes; Windows: no), and openkal states
  no property for it. A program that wants both everywhere listens twice, at
  `0.0.0.0` and at `::`, where its systems allow that. Restart condition: an
  openkal property for the IPv6-only choice.
- **A connection waits as long as the system does.** `kal_conn_open` has no
  bounded form (`openkal.timeout` bounds an accept, a read and a wait), so a
  connect to an address nobody answers ends when the system gives up (on Linux
  about two minutes). An accept is bounded through `ipc::listener::accept_for`.
  Restart condition: a bounded open in openkal.timeout.
- **No interfaces.** The addresses of this machine are not listed, for the
  reason names are not resolved.

## Errors

From openkal, with the endpoint in the context: `listening on [::1]:0: not
supported` (no IPv6), `connecting to 192.0.2.1:80: refused`, `listening on
0.0.0.0:80: permission` (a port the system reserves), `... in use`. `parse`
answers `errc::invalid` with the text and what is wrong in it (`"1.2.3" is not
an address: three parts, IPv4 has four`).

## Tests

`tests/net_test.cpp`: the text of addresses (every form above, both ways, and
what is refused); a listener at `0.0.0.0` and at `::` reached on each loopback,
each end's endpoint; and two programs off the loopback. For the last the test
is given an address of this machine that is not a loopback one,
`OS_NET_ADDRESS` (and `OS_NET_ADDRESS_V6`, with its scope where it is
link-local): it listens at the unspecified address of the family, starts a copy
of itself that connects to the given address, and checks that the bytes cross
both ways and that the peer it accepted is that address, not a loopback one.
CI finds the address on each runner with the system's own tools and fails the
step when it finds none; without the variable the test says that part was not
run, which is not a pass. The same file runs natively, hosted and as an ok
image on the four hosts; under Emscripten it is not built (it starts a program).
