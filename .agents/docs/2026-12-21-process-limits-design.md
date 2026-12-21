# What a started program may use: memory and processor time (`mcpplibs.os.process`, 0.4.20)

2026-12-21. A program that starts others on behalf of someone it does not trust
entirely (a plugin host, a build's workers, a tool an agent runs) bounds what
they may take, so that one of them cannot take the machine: memory and processor
time, and the program ended when it passes either. openkal has held a unit to a
memory ceiling since 0.20 (clause 11 entry 43: `kal_process_job_limit`,
`KAL_JOB_LIMIT_MEMORY`, held by the environment where it can — `HARD` — and
otherwise observed by the implementation and ended on the excess —
`SUPERVISED`), and reports any program's processor time (`kal_process_info`,
`program_info::cpu_ns` here). This module has used neither for a limit. It
adds the limits to `spawn_options`, the usage and the ceiling to `owned_unit`,
and the reason a limit ended a program to `exit_status`.

## What is added

| | |
| --- | --- |
| `limits` | `memory` (bytes, as the unit's usage counts them) and `processor` (the program's processor time, user and system), each optional |
| `spawn_options::limits` | the limits the started program is held to |
| `limit_kind` | `none`, `memory`, `processor` |
| `exit_status::limit` | which limit ended the program (`none` when none did) |
| `owned_unit::limit_memory(bytes)`, `owned_unit::usage()` | a declared unit's memory ceiling, and what it uses (`unit_usage`: members, memory) |
| `how_limited(limit_kind)` | how this environment holds that limit: `held` (by the system), `supervised` (observed and ended), or `none` |

## Memory

The ceiling is the unit's: a unit is the set of programs that end together, and
a limit ends all of it (openkal's rule — ending the largest alone would leave
the others waiting on it). So `limits::memory` needs a unit: `own_unit` or a
`declared_unit`; without one the start is refused with `errc::invalid`, never
started unbounded. The ceiling is placed between the start and the program's
first instruction where openkal starts it in a unit already limited (a declared
unit takes its ceiling before the start), and at once after the start
otherwise. Which memory is counted is the environment's (resident set,
footprint, committed), as openkal states.

## Processor time

openkal has no processor limit. This module supervises one, the same way on
every system that tells a program's processor time (`kal_process_info`): one
thread for all supervised programs reads each one's time every 20 ms and ends
its unit, or the program where it has none, once the time is past the limit
(`supervised`; the program may run up to one interval beyond it, and a little
more while the system takes it down). `wait` reports `limit_kind::processor`.
A program's own time is counted, not the programs it starts: openkal reports
no unit's processor time. The supervision lasts while this program holds the
`process`: a program let go (`detach`) or outliving this one is no longer held
to it. Linux's `prlimit(2)` with `RLIMIT_CPU` could hold it by the system,
in whole seconds; that is left for when a caller needs a limit that outlives
its supervisor.

## What is not added

A program's reach — the files and the network it may use. Files are held
already: `grants` with `confine` (openkal 0.23) keep a program to the
directories given it, by the system where it can. The network is not: holding
a program off the network has to happen in the program before its first
instruction (Landlock's network rules or a seccomp filter on Linux, a sandbox
profile on macOS, an AppContainer without network capabilities on Windows), and
only openkal's start runs there. So it comes with an openkal addition — a start
flag and a property for each environment that can hold it — and is listed here
as not done, with that as the condition for doing it.

## Per environment

| | memory | processor |
| --- | --- | --- |
| Linux | supervised (openkal-linux) | supervised |
| macOS | supervised (openkal-macos) | supervised |
| Windows | held (a job object's ceiling) | supervised |
| an ok image, the Web | none (`errc::not_supported`) | none |

`how_limited` answers from openkal's properties (`KAL_PROCESS_PROP_JOB_LIMIT_HARD`,
`..._SUPERVISED`) and the platform, so a program knows before it starts anything.

## Tests

A program that allocates past a ceiling is ended with `limit_kind::memory`, and
one under it runs to its end; a program that spins past a processor limit is
ended with `limit_kind::processor` within a stated bound, and one under it ends
as it ends; a memory limit without a unit is refused; `owned_unit::usage`
counts a member's memory; `how_limited` agrees with what happens.

## Since: the network and a unit's time (0.4.21)

openkal 0.27.2 added the start flag and the unit's time this design waited for
(clause 7.25). `spawn_options::no_network` passes `KAL_SPAWN_NO_NETWORK` where
`KAL_PROCESS_PROP_NO_NETWORK` is claimed (Linux by a seccomp filter, macOS by
the sandbox; Windows does not claim it) and is refused elsewhere.
`unit_usage::processor` reads `kal_job_usage::cpu_ns` where
`KAL_PROCESS_PROP_JOB_CPU` is claimed, and the processor supervisor reads the
unit's time instead of the program's when the program runs in a unit there, so
the programs it starts are counted. The supervision stays here rather than in
openkal's `KAL_JOB_LIMIT_PROCESSOR` so that `wait` can tell a processor limit
from a memory ceiling, which openkal reports with one status.
