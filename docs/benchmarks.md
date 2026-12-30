# Benchmarks

## The core control call benchmark

`weivel-benchmark-control-call measure` prints the median, p99 and spread of one `weivel_get_service` on a warm core;
`gate <budget-file>` exits 1 when the median is over `benchmarks/budget.txt`, and 2 when the budget is missing or
malformed or nothing was measured. A repetition makes a core of its own, warms it with 200000 calls, then times 2000
batches of 1000 calls. It runs 5 repetitions, each from a cold core, and every statistic reports the lowest of its 5
(rev 52), the gate judging that median; each statistic prints its repetitions on the line after it, `repetitions
<statistic> <first> ... <fifth>`, after `repetitions_a_row 5` among the counts, and the spread is of the reported
quartiles. A whole `measure` took about 2.6 seconds on a Windows workstation. A timing verdict from an unoptimised
build means nothing, so the committed-budget test runs in a Release build only and skips elsewhere.

The committed budget, `median_nanoseconds 360`, is 2.5 times the slowest CI runner's highest median. The core's
drift job measured these medians in Release on 2026-11-12, four readings per runner over two runs: Windows 133.0 to
143.9 ns, macOS 85 to 97 ns, Linux 63.2 to 69.3 ns. The factor is wide enough for runner noise and narrow enough that
an added system call, allocation or sleep in the call path trips it. Those medians are single readings, taken before
the median reported its fastest repetition, and the budget stands until CI's fastest repetitions reset it.

## The cross-process round trip benchmark

`weivel-benchmark-cross-process measure` measures a call's cost between two processes over the standard's transport
(`weivel/wire_endpoint.h`), C to C, with no codec in the path: it starts itself again as a server (a fork on Linux and
macOS, the program run again on Windows), which listens at a fresh endpoint, a socket in a new directory only this user may enter
or a pipe named at random, and takes one connection whose handshake proves a fresh random 32-byte secret; the server
then echoes every frame until the connection closes. The measuring side writes a whole `CALL` frame and reads the echo
back, one round trip at a time: 200 round trips of a 64-byte payload to warm up, then 2,000 timed, and 5 of a 1 MiB
payload, then 100 timed. It prints `round-trip-64-median`, `round-trip-64-p99` and `round-trip-1mib-median` in
nanoseconds, one `key value` line each, after the counts and the platform. `gate <budget-file>` exits 1 when any of
the three is over its budget, and 2 when the budget is missing, malformed or holds no line for one of the three on
this platform, or when nothing was measured, the server included: a server that does not end cleanly once the
connection closes fails the run. A read has no deadline of its own, so a watchdog interrupts the connection once the
round trips have taken 60 seconds, and a hung server ends the run with 2 rather than hanging a gate that runs as a bare
CI step.

**Every row reports the fastest of its repetitions** (rev 52). A shared runner's noise only ever adds time, so a single
reading makes a budget either flaky or, raised over every outlier, too loose to catch anything. The program measures
each row 5 times in the one run, on the connection or engine pair it uses, each repetition warming up again as above,
and reports the lowest of the 5; `gate` judges that. The single-call rows take 2,000 timed calls a repetition, so their
5 together cost one reading of 10,000. A row's repetitions are spread over the run, the bare rows' two and the engine's
single calls taking turns within each repetition, since the noise comes and goes in time. The p99 rows report the lowest
of their 5 p99s rather than the p99 of the repetition whose median was fastest: each row is then its own fastest
repetition by one rule, and the slow tail a noisy moment adds is exactly what that rule removes. `engine-over-transport`
is the ratio of the two reported values, not a ratio of any one repetition. Each row but the ratio prints its
repetitions on the line after it, `repetitions <measure> <first> ... <fifth>`, in the order taken, after
`repetitions_a_row 5` among the counts. A whole `measure` took 9.6 to 11.1 seconds on a Windows workstation and 19 to 41
seconds on Linux in Docker Desktop on the same machine, the slowest system measured, whose loaded run spent, by its
readings, about 33 seconds of the engine's connection inside its 60 second watchdog, about what a single reading of
10,000 calls a row cost there.

`benchmarks/cross-process.txt` holds the budgets, a line `<measure> <platform> <number>` each, the measure one of the
three above or of the engine's seven below and the platform `linux`, `windows` or `macos`, each pair once, the fields
one space apart and the number a plain decimal of at least 1 (no sign, exponent or hex), a CRLF line end read as a line
end. The budgets are 2.5 times each platform's highest reading in CI's own Release measurements, the medians from the
medians and the p99 from the p99, as the core's control call's were, and not the S-102 spike's figures on a workstation.
They are the fastest repetitions of the standard's drift job at f387e6c on 2026-12-12 (runs 49000834169 and
49002021922), every row but the ratio budgeted, the engine's included. The two runs differed most between runners, not
within one: Windows read the bare 1 MiB at 671 and 238 us and the engine's 64-byte call at 157 and 85 us, so a
budget is 2.5 times the slower runner's reading. Highest readings: Linux 20.4 us median, 30.9 us p99, 176 us for 1
MiB, engine 77.7 us, 93.3 us p99, 547 us for 1 MiB, 2.8 us loopback, 151 us callback, 42.2 us a pipelined call;
Windows 44.7, 75.8, 678, engine 158, 206, 2909, 4.5, 319 and 16.1 us; macOS 18, 65, 489, engine 65, 221, 975, 3, 149
and 104 us. `engine-over-transport` has no budget line, since this file holds absolute rows only.
`cross_process_measure_prints_the_statistics` runs in every build, so CI exercises the server, the handshake and
the echo on all three systems, and `cross_process_gate_holds_the_committed_budget` holds the committed lines in a
Release build and skips in any other.

## The engine's rows

The same program, run the same two ways, then measures the wire engine (`weivel/wire_engine.h`) on the probe contract of
the standard's tests (`test/wire/probe.h`), the rows of spec 10.11 the kit owns, C to C. After the bare round trips it
starts itself again as `serve-engine`, which makes one of the standard's drivers (`weivel/wire_driver.h`), exports one
provider of the probe and of `takes` (`test/wire/kinds.h`), served by the engine through libffi, and listens at a fresh
endpoint with a fresh secret, as the bare server does; this side makes a driver of its own, connects, stands the probe's
mirror and calls it through the driver's stand-in, each call answered before the next. `engine-round-trip-64` and
`engine-round-trip-64-p99` are the median and p99 of 2,000 timed `scalars` calls after 200 to warm up, `scalars` being
the call a language's `engine-call` row makes; `engine-round-trip-1mib` is the median of 100 timed `reflect` calls after
5, each carrying a 1 MiB `bytes` in its sample and answered the same sample back, so 1 MiB crosses each way as in the
bare row, the release of what it answered left out of the time. `engine-callback` is the median of 2,000 timed `visit`
calls of `takes` after 200, each handing a C listener across for one value, which the provider calls back across once
before it answers, so a callback's round trip in the other direction is inside each call. `engine-pipelined` is 64
threads, the served cap of non-blocking calls on one connection (spec 9.7), each making 100 `scalars` calls through the
one connection after 10 to warm up, timed from when every thread has warmed up to when the last one ends, so up to 64
calls are in flight at once and their frames queue behind one another both ways; it is reported as that wall time over
the 6,400 calls, in nanoseconds a call, so a slower engine reads higher as on every other row, and its reciprocal prints
beside the counts as `engine_pipelined_calls_a_second`. Its 5 repetitions run after every repetition of the other engine
rows: once 64 threads had called, a single call read about half again as slow on Windows, so a single call's repetition
after one would measure another state than its first. `engine-loopback` is the engine's own cost: two engines in this
process on one thread, the bytes each writes fed straight to the other and each call the provider's engine hands its
pool made on the same thread, so no transport, thread or wake is in it; it is the median of 2,000 `scalars` calls
through the engine's staged `call` after 200 to warm up. `engine-over-transport` is `engine-round-trip-64` over
`round-trip-64-median` of the same run: what the engine and its driver add to the transport. The rows print after the
bare three, in nanoseconds but for the ratio, printed to three places. The same 60 second watchdog guards the engine's
calls, ending their connection, which answers every call waiting on it, and a server that does not end cleanly fails the
run.

**The `call` mode** measures a call into another program, so a language can time a C caller in another process
against its own host. `weivel-benchmark-cross-process call <endpoint>` reads the secret from
`WEIVEL_BENCHMARK_CROSS_PROCESS_SECRET` as the servers do, 64 hex digits of 32 bytes, makes a driver, connects to the
export listening at `endpoint`, retrying for up to 10 seconds, and stands the one provider it lists of the probe, and of
`takes` beside it when it lists that too, under the ids the standard's text gives them, `wire.probe` and
`wire.takes-definition`; any other provider is refused. It then times `scalars` and, with `takes`, the
`visit` that calls a C listener back once, exactly as `engine-round-trip-64` and `engine-callback` are timed: 5
repetitions of 2,000 timed calls after 200 to warm up, under the same 60 second watchdog. It prints `platform`, the
counts, and `call-round-trip-64` and, with `takes`, `call-callback`, each the fastest repetition's median in
nanoseconds with its repetitions on the line after it, then ends its connection and exits 0, or 2 when nothing was
measured. It judges nothing: the language's harness divides its readings by the kit's own rows of the same job.
`cross_process_call_measures_another_programs_export` runs it against the program's own `serve-engine` in every build.

**The `serve-probe` mode** is a peer a language's suite tests its importer against: a C exporter in another program,
serving every operation of the probe, so a consumer written in the language calls C across the wire as it would call its
own language's exporter. `weivel-benchmark-cross-process serve-probe <endpoint>` reads the secret as the servers do,
exports the probe alone at `endpoint` and serves one connection, exiting 0 once its caller ends it. It waits at most
120,000 pauses of 1 ms for that connection and as many again for its end, then stops and exits 2, ending the connection
even while its caller still uses it. That is at least 120 s each, and longer by what the system adds to a pause: 134 s
measured on Linux, 38 to 39 minutes on a loaded Windows machine. So a suite ends its connection, or the peer's process,
itself and never counts on the limit. `scalars` answers as `serve-engine` does; `reflect`, `tree` and `outline` answer
what they were handed; `find` answers its key when its keys hold it and refuses otherwise; `open` opens a walk at
position 0, refusing an empty label, and each `step` moves it on by the number of points handed and answers where it
lands. An operation handed no sample, value, key, keys, label, cursor or node, or a key missing among its keys, refuses
with a detail and a fix, its line printed without a name it was not handed; the contract gives `step` no refusal to
fill, so its caller gets the status and stderr the reason. Missing points cross as none, and `find` reads no bytes, so
neither is refused. Each call and each release prints one line on stdout as it happens, flushed at once: `called
scalars`, `called reflect`, `called tree`, `called find <key>`, `called open <label>`, `called step <label>` and `called
outline <root label>`, then `released reflection`, `released tree`, `released outline`, `released refusal` and `released
cursor <label>`. A key or label is printed with each control character and each line or paragraph separator (U+2028,
U+2029) as `\uXXXX`, four lower-case hex digits, and each backslash doubled, so no name ends its line or starts another.
Calls run on the engine's pool, so lines of calls made at once may come in either order. It times and judges nothing.
`probe_peer_serves_every_operation_and_prints_each_call_and_release` runs it with its stdout piped into
`test/probe_peer_test.c`, which calls each operation through a driver's stand-in and holds the lines to one for each
call and release it made.
A language builds the program by configuring `benchmarks/` on its own, with `-DWEIVEL_STANDARD_SOURCE_DIR`,
`-DWEIVEL_CORE_SOURCE_DIR` and `-DLIBFFI_SOURCE_DIR` naming its checkouts, as it builds `test/stub-host`; configured
so, the folder builds the cross-process program alone.

No engine row has a budget yet (rev 23): each ships measured and reported with no line, and `gate` prints `budget
<measure> none` for it and does not judge it. Its lines come once CI's Release runs have read every runner, from the
samples the commit that adds them lists, the six absolute rows taking 2.5 times the slowest runner's highest reading. A
row carried on any platform must be carried on this one, or the gate exits 2, so a row cannot be judged on one runner
and silently skipped on another.

## The whole tick benchmark

`weivel-benchmark-tick measure` measures what a game's frame costs when its world step is a plugin (rev 55): many
bodies, each stepped once a frame through a plugin call, against the same work built as one binary with plain C calls.
The world is 4,096 bodies seeded from one fixed seed through SplitMix64, each a position across, a height and a speed
each way, all doubles. A frame steps every body once through `step` of the `tick_world` contract
(`benchmarks/tick_world.h`): gravity, its motion wrapped across a world 4,096 wide, a gust fixed by the frame's number,
and a bounce off terrain laid out as three octaves of value noise, the world generation, in `tick_world_step.c`. The
step uses no function of the platform's libm but `floor`, so a language can write the very same step. Each body's
answer is its input on the next frame.

Every row is in nanoseconds a frame, the median of its timed frames, and reports the fastest of 5 repetitions (rev 52),
each repetition seeding the world again and warming up again:

| Row | Each body stepped |
| --- | --- |
| `tick-one-binary` | by a plain call of `tick_world_step`, compiled into the program |
| `tick-described` | through the `tick_world` definition the plugin library `weivel_conformance_tick_world` answers, `step` read from the definition on every call as a host calls it; weivel-describe describes the library's contract, and its `step` is the library's own copy of the same step |
| `tick-event` | by one event of the standard's event bus (`weivel/event_bus.h`): the plugin `tick.host` publishes a number naming the body on `tick.step`, the frame's events are delivered once, and the listener of the plugin `tick.physics` steps the body it names with a plain call; the queue holds a whole world, so none is dropped |
| `tick-cross-process` | through a driver's stand-in for the same provider, which a driver serves through libffi in a second process, this program started again as `serve-tick`; one call a body |

`tick-described-over-one-binary`, `tick-event-over-one-binary` and `tick-cross-process-over-one-binary` are each row over
`tick-one-binary`, ratios of the reported values printed to three places. The described definition's target is 1.0:
between native code a call through a definition is one indirect call.

**Why the comparison is fair.** Both paths run the one source, `tick_world_step.c`, compiled into the program and into
the plugin library, each in a translation unit of its own and with link-time optimisation off on both, so the compiler
can inline neither call nor vectorise across the bodies on either path; a plugin's boundary cannot be crossed by the
compiler, and the one binary is built so the compiler does not cross it either. No frame folds away, since each body's
answer feeds the next frame. Every repetition of every row must leave the very world the one binary leaves after the
same frames, compared as an FNV-1a checksum of the bodies' bytes, or the run ends with 2: a path that skipped, repeated
or changed one step fails rather than reading fast. The checksum prints as `tick_world_checksum`. A language's harness
compares its paths against its own one binary rather than this checksum, since a compiler may fuse a multiply and an
add on one platform and not on another.

**How it is sampled.** 20 frames warm up and 200 are timed, each frame timed on its own. The three rows in this process
take turns within each repetition, since the noise comes and goes in time; the row across processes runs after every one
of them, so on Linux and macOS its server is forked while this process runs no thread of its own. A frame across
processes is 4,096 round trips, so that row warms up 1 frame and times 2, under a watchdog that ends its connection after
120 seconds. It prints `platform`, the counts and the checksum, then each row with its repetitions on the line after it,
`repetitions <row> <first> ... <fifth>`, then the three ratios. `brief` runs the same rows on 256 bodies, 2 frames to warm
up and 8 timed, 1 and 1 across processes, and `tick_brief_reports_every_row` runs it in every build and holds it to rev
52's reporting. A whole `measure` took about 10 seconds in a Release build on a Windows workstation, nearly all of it
across processes.

Read on that workstation in Release on 2026-12-13, three runs: `tick-one-binary` 115.8 to 125.0 us a frame, about 29 ns
a body; `tick-described-over-one-binary` 0.940, 1.001 and 1.000; `tick-event-over-one-binary` 8.85 to 9.98, the bus
copying and queueing each event; `tick-cross-process` about 432 ms a frame, 105 us a call, 3,450 to 3,680 times the one
binary, which is why crossing processes is an isolation tool and never a hot path. No row has a budget line: the
Release readings of CI's runners set them, and the program reports them without judging until then.


## The language benchmark rows

Beside `control-call`, a language that binds descriptions carries the `described-call` row, and a language that moves a
blocking call off its calling thread carries `blocking-call`: the described fixture's walker `wait` through a bound
object, over the same `wait` called through a bare binding off the calling thread. A language that drives the wire
engine (`weivel/wire_engine.h`) through a binding of its own carries the engine rows of spec 10.11 that its file is given, each a call through the language's
engine binding and whatever moves records between the engine and the language (TypeScript's pump), over the kit's C
to C measure of the same call on the same runner (the engine's rows above):

| Row | File | A call of the probe contract's `scalars` |
| --- | --- | --- |
| `engine-call` | `typescript.txt` | by a consumer of the language on a provider of the language in another process |
| `engine-call-to-c` | `typescript.txt` | by a consumer of the language on a C provider in a C host program |
| `engine-stand-in` | `typescript.txt`, `rust.txt` | by a C caller in the language's host, through a stand-in, on a C provider in another process, the program's `serve-engine` |
| `engine-run` | `typescript.txt`, `rust.txt` | by a C caller in another process, the program's `call` mode, on a C provider in the language's host |
| `engine-serve` | `rust.txt` | by a C caller in another process, the program's `call` mode, on a Rust `Methods` provider served HOST_NATIVE |

Each of those five is over `engine-round-trip-64`. Three more are not over it: `engine-invoke` (`typescript.txt`) is a
`@blocking` C operation of the host called through the engine's `invoke`, over the same call through koffi's `async`;
`engine-callback` (any language's file) is a listener lent across and called back once per call, over the kit's own
`engine-callback`; and `engine-pipelined` (`typescript.txt`) is calls with 64 non-blocking calls in flight on one
connection, the served cap, over the kit's own `engine-pipelined`. All of these
bounds live in the language's file under `benchmarks/`, and the budgets below state how each row is measured.

A language reports its own calling forms of the whole tick beside them, each a ratio of nanoseconds a frame over the same
world stepped by a plain call in the language's own one binary, the step called directly with no plugin between:

| Row | File | Each body of the world stepped |
| --- | --- | --- |
| `tick-methods` | `rust.txt` | by a Rust consumer through the typed definition of a `tick_world` provider made with Rust's `Methods` |
| `tick-bound-call` | `rust.txt` | by a Rust consumer through `BoundDefinition::call` on the `tick_world` definition it resolved |
| `tick-plugin-to-plugin` | `typescript.txt` | by a TypeScript plugin through the `tick_world` of another TypeScript plugin in the same host |
| `tick-event` | any language's file | by one event of the standard's event bus a body, a listener of the language stepping the body it names |

The shared work is the kit's: a harness writes `tick_world_step.c`'s step in its language with the same constants and
the same order of operations, seeds the same 4,096 bodies, and times as the kit does, 20 frames to warm up and 200
timed, the median frame of each of 5 repetitions and the fastest of them reported, the repetitions printed beside it.
Every path's world must equal the language's own one binary's after the same frames, or the harness reports nothing.
`language_budget_of_<language>_is_well_formed` accepts `tick-methods` and `tick-bound-call` in `rust.txt` alone and
`tick-plugin-to-plugin` in `typescript.txt` alone. No line of any of them is guessed (rev 23): a language ships the row
measured and reported with no line, and the lines come from CI's readings on every platform.


## Benchmark budgets

Every timing bound lives in this kit, so no implementation sets its own. `benchmarks/budget.txt` is the core's: one line,
`median_nanoseconds <number>`, the median a Release build of the core's control call may take, held by
`weivel-benchmark-control-call gate`.

Every row, the kit's own and every language's, reports the fastest of several repetitions taken in the
same job, and prints each repetition's value beside it (rev 52); a ratio of two such rows is the ratio of their fastest
values. How many repetitions and how each is sampled is each harness's own, stated in its docs, as long as every
repetition is measured the same way, and a bound is set from such fastest readings.

A language implementation reads its bounds from `benchmarks/<language>.txt` of the kit commit it pins. Each line is
fields separated by one space:

- `<gate> <platform> <number>`: `control-call` is weivel's control call over the same core function called through
  the bare binding, `library-call` a C library function reached through weivel over the same function reached
  directly, with the same arguments and its answer released the same way. A host that registers definitions adds a
  definition row to `library-call`: an operation of the echo library's definition called through the definition a
  consumer resolved, over the same operation called through the pointer the definition's symbol answered. The two
  are the same pointer, so the ratio is 1 by construction and bounds only the measurement's noise, provided that:
  each path is handed the one address itself, never a place of its own that holds it, since a load from a path's own
  place can alias the operation's stores on that path alone; and both paths read the operation's function pointer out
  of the struct the same way, both once before the timed loop or both on every call, since one load more per call on
  one side is a cost and not noise. A language may sample this row in rounds and batch lengths of its own, unlike its
  same-language pair's, stating its sampling in its docs. The row is judged by its platform's noise bounds
  and `noise-margin`, as the same-language pair is, carries no line of its own, and its gate is the identity
  `library/a-definition-is-the-providers-own-pointer` witnesses. `described-call` is a language binding a described
  definition generically: an operation of the standard's `described` fixture called through the bound object a
  consumer resolved, over the same operation called through a bare binding of the fixture's structs written by hand,
  with the same input and its answer and refusal released the same way. It is required of every language that
  `checks/languages.txt` does not list as `layer-exempt` from `description/binding`, since each of those binds
  descriptions, and on every platform of every backend its file names; a language exempt from it, as C is, need not
  carry it, and one that carries it carries it on every platform of every backend. `blocking-call` is a language
  that calls a `@blocking` operation off its calling thread: the described fixture's walker `wait` through the bound
  object a consumer resolved, over the same `wait` moved off the calling thread the same way through a bare binding,
  each call awaited before the next. The way to another thread and back is on both sides, since its time is the
  machine's and not the language's. It is optional, carried by a language whose binding moves a blocking call off its
  calling thread, and on every platform of every backend once carried. Every engine row is optional too, carried only in a file the table
  above gives it (`language_budget_of_<language>_is_well_formed` refuses it in any other), and on every platform of
  every backend once carried; each sample of a row of single calls is the median of 10,000 timed round trips after
  1000 to warm up, each call answered before the next, over the C to C median taken the same way in the same job.
  No line of one is guessed (rev 23): a language binding the engine first ships the row measured and reported with no
  line, so its gate reports without judging, and the commit that adds the lines once CI has measured every platform
  lists the samples, each line the highest ratio read there, which `ratio-margin` then bounds as it bounds every other
  ratio.
  A C layer crosses no foreign interface, so its bare call is the same
  control call made through the core's function table without the layer's wrapper, and `control-call` bounds what
  the wrapper adds. The platform is the runner's system, `linux`, `windows` or `macos`, whatever the language itself
  calls it. The number is the highest per-round median ratio CI measured there, and the bound is that number times
  `ratio-margin`. A platform with no line has no bound, and a gate run there fails. A language that reaches C through
  more than one backend names the backend after the gate and a hyphen, `control-call-ffm`, and bounds each backend's
  gates on every platform; its noise lines stay per platform, since the same-language pair crosses no backend.
- `ratio-margin <number>`: how far over its highest measured ratio a run may go.
- `quiet-noise <platform> <number>`: how far from 1 the ratio of two paths of identical cost is on a quiet run there.
- `worst-noise <platform> <number>`: the noisiest such deviation measured there, times a stated margin; a run whose
  two identical direct paths differ by more is refused as too noisy to judge, which fails the gate. The noise is per
  platform because the runners differ by more than a margin can carry: in C, macOS's two identical paths differ by
  about twelve times what Linux's and Windows' do at the median and over twenty times at the worst, so one bound either
  refuses a quarter of macOS runs or barely judges Linux and Windows.
- `noise-margin <platform> <number>`: how many times its own noise, or its platform's quiet noise when it was
  quieter, a same-language pair there may differ by. It is per platform for the reason the noise is: one margin is
  set by the noisiest platform's largest sample, and in Java's samples macOS's would let a quiet Linux pair differ by
  half again what Linux's own samples ever needed.

Each required gate and each optional gate a file carries, each noise bound and each noise margin on each platform, and
the ratio margin, appears exactly once, every number positive; `language_budget_of_<language>_is_well_formed` holds
each file to that. A platform with no noise line has no noise bound, and the same-language gate run there fails.

**The same-language gate in every language is the identity check**: the service a consumer resolves is the
provider's own object, pointer equality in C and reference identity elsewhere. The noise bounds only judge the
timing a language reports beside it. A C layer also gates its control call through its wrapper against the core's
own `budget.txt`, and its `c.txt` bounds what it adds over the core's table and over a C library's own function.

`typescript.txt` carries `weivel/typescript`'s ratio bounds as its Test workflow measured them on 2026-11-14 in Test
runs 43592067436, 43592102705, 43592105961, 43592109026, 43592111939 and 43592115298: the control call,
weivel_get_service through the wrapper with the core's timer armed, over the same weivel_get_service on the same core
through the very koffi function the wrapper calls, and the echo library's call through the host's library service over
`echo_echo` with the same input through a bare koffi binding, its answer released as the host releases it. The commit
that sets them lists the samples. Its `described-call` bounds are as its Test workflow measured them on 2026-11-20,
seven samples a platform, in attempts 1 to 6 of Test run 44739578781 and attempt 1 of Test run 44741595646: the
described mirror's `reflect`, a sample holding a text and a counted array of three texts in and its reflection out,
through the bound object a consumer resolved, over the same operation through a bare koffi binding of the fixture's
structs declared by hand. The commit that sets them lists the samples. Its `blocking-call` bounds are as its Test
workflow measured them on 2026-12-30 on branch `fix/benchmark-gates-measuring`, under Node and Bun, with no other test
file beside them, in Test runs 52767603104 (Windows and macOS) and 52773933539 (Linux and Windows): the walker's `wait`
through the bound object, which runs it on koffi's worker and settles a promise, over the same `wait` on the same
worker through a bare koffi binding. The commit that sets them lists the samples. Its noise bounds are as they stood on
2026-11-13, written once per platform, the same number on each since they were set from all platforms at once, in Test
runs 43438389364 and 43441441323.

`c.txt` carries `weivel/c`'s bounds as its Release `benchmarks` job measured them on 2026-11-14, ten repetitions a run
in Test runs 43573264428, 43573863406, 43574266777, 43574269766, 43574787768, 43574795017 and 43574798533: the
control call through the wrapper over the same call through the bare table, and the echo library's call through the
host's library service over the same function called directly. The noise is of million-call batches, where the two
direct paths and the call through what the consumer resolved run the very same instructions, in the last three of
those runs and in Test runs 43575892921, 43577159522, 43578132489, 43579040223, 43579429710, 43579838546,
43580238459, 43580495133, 43580741472, 43581113400 and 43581462702, re-measured once the macOS runner refused runs as
too noisy against one bound for every platform. The commit that adds the file lists the ratio samples, and the commit
that makes the noise bounds per platform lists every noise sample and how each noise bound follows from them.

`java.txt` carries `weivel/java`'s bounds as its Test workflow's `benchmarks` job measured them on 2026-11-15, ten
repetitions a run on each of its two backends, in Test runs 43665043985, 43665044351, 43665047536, 43665050907,
43665054380, 43665057974, 43665060963 and 43665064420. A ratio gate names its backend: `-ffm` is the foreign function
API on Java 22 and later, `-jna` is JNA on Java 8 to 21. The control call is weivel_get_service through the wrapper,
with the core's timer armed as a host arms it, over the same function of the core's table on the same core, plugin and
id called bare; the library call is the echo library's `echo_echo` through the host's library service with a heap
array, over the same function called bare with the same bytes copied in and its answer copied out and released as the
host does. The noise is of million-call batches on the provider's own object, each batch on a path object made for it,
pooled over both backends since the pair crosses none. The commit that adds the file lists every sample, how each
bound follows from them, and what the outliers were.
Its `described-call-ffm` and `described-call-jna` bounds are as its Test workflow's `benchmarks` job measured them on
2026-11-20, one gating sample a backend and platform in each of attempts 1 to 6 of Test run 44775350720 and attempt 1
of Test run 44776432788, macOS one fewer since the first attempt's macOS job was cancelled: the described
mirror's `reflect`, a sample holding a text and a counted array of three texts in and its reflection out, through the
bound operation a consumer resolved, over the same operation through the mirror's own function pointers with the
fixture's structs declared by hand, every member the binding answers copied out into Java values and the reflection
released as the binding releases it. The samples of Test run 44765952616 are not among them: they measured the
binding before its answers became shared-key values, a path that no longer exists. Java's hand control writes per call
only the members it changes, where TypeScript's koffi control encodes its whole struct each call, so the Java gate is
slightly stricter and never falsely green. Its `worst-noise` on every platform was re-derived on the same day, the
noisiest noise sample times 1.5 as before, from every noise sample of those runs, of Test run 44765952616 attempts 1
to 6 and of Test run 44752588723 attempt 1. Three definition or same-language samples had tripped the old bounds: on
Linux 0.004118 in 44752588723 and 0.009986 in 44776432788, and on Windows 0.014668 in attempt 4 of 44765952616.
macOS's stands, since none of the new samples is as noisy as the samples it was set from. The commit that sets them
lists every sample.

`rust.txt` carries `weivel/rust`'s bounds as its Test workflow's `benchmarks` job measured them on 2026-11-25. Its
`control-call` lines are as attempts 1 to 4 of Test run 45612902972 measured them, ten repetitions an attempt on each
system: a release run on a platform this file gives no line measures ten samples of each gate and fails. Its
`library-call` and `described-call` lines are as the gating runs measured them once the binding stopped allocating per
call, one sample a platform in each of Test runs 45626651757, 45626668798, 45626676146, 45626684542, 45626692642,
45626701056, 45626707802, 45626714886 and 45626720081, macOS one fewer since one of its jobs was cancelled before a
step ran. The control call is weivel_get_service through the wrapper, on a host whose timer is armed on the system
scheduler, over the same function of the core's table called with the very core the wrapper calls; the library call is
the echo library's `echo_echo` through the host's `LibraryService`, the function found by name once, 16 bytes in, over
the same function reached through the platform's loader and called directly, its answer released through
`echo_release` on both. Its `described-call` is the described mirror's `reflect`, a sample holding a text and a counted
array of three texts in and its reflection out, through the `BoundDefinition` a consumer resolved, over the same
operation through the fixture's structs declared by hand in the benchmark alone, every member copied out into Rust
values and the reflection and the refusal released after every call on both. Rust runs a blocking operation on the
calling thread, so it carries no `blocking-call`. Its noise is of million-call batches of the same-language pair and of
the definition row's batches of 20 000 calls, pooled over every run named above. The commits that set the lines list
every sample and how each bound follows from them.
