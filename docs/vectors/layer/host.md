# Layer `host` vectors

## The `host` op

A `host` vector runs a language's host program, the program `weivel/host.h` of the standard describes, against the
kit's stub provider `stub-host`, and judges what the provider was told. Every language ships a host program and sits
these vectors, except Java until it has a JVM plugin context (task S-47 of weivel's records), which
`checks/languages.txt` exempts from `host/` with a `layer-exempt` line; the runner knows
the op so the vectors load, with no adapter to answer it. Every host vector covers `host`, the host contract.

**The library.** `stub-host` is `test/stub-host/` of the kit, the target `stub-host`: `stub-host.dll`,
`libstub-host.so` or `libstub-host.dylib` in the build's `bin` directory, under `bin/<configuration>` for a
multi-configuration generator. A suite builds it by configuring `test/stub-host` as a project of its own with
`-DWEIVEL_STANDARD_SOURCE_DIR` set to its standard sibling and `-DWEIVEL_CORE_SOURCE_DIR` to its core sibling, and
building that one target; inside the kit's own build it is built beside the kit's other fixtures. Its declaration is
`declarations/library.json` in that project's build directory, beside each further one below. The build writes them
from `test/stub-host/`, with the revision of `weivel.host` the standard's header states, which the library's text
takes from there as well. It serves two definitions:

- `weivel.host`, the definition `weivel_standard_host` answered by `stub_host_definition`;
- `weivel.scope`, the definition `weivel_standard_scopes` answered by `stub_host_scopes_definition`, which nests the
  standard's config, secrets, paths and log.

The library carries both in a text of its own, `stub_host_contracts`, as every library serving a standard service does,
and with them `stub-host.echo`, a contract made at run time. `weivel-describe` writes it from the standard's headers and
the kit's. Each further declaration below names a text of its own, since a declaration and its text list the same
contracts.

It names nothing of any application, and it keeps everything in memory except its record.

**`stub-host.json`.** `start` reads its first argument as a directory and reads `stub-host.json` there. A path in the
file is joined to the directory with a `/` unless it is absolute; every path the plan answers is joined so. The file
is an object:

```json
{
  "mode": "serve",
  "libraries": [{ "binary": "lib/one.dll", "declaration": "lib/library.json" }],
  "plugins": [
    {
      "name": "alpha",
      "directory": "alpha",
      "manifest": "alpha/manifest.json",
      "entry": "alpha/entry.js",
      "scope": true,
      "settings": { "greeting": "hello", "count": 3, "on": true }
    },
    { "name": "beta", "directory": "beta", "manifest": "beta/manifest.json", "entry": "beta/entry.js",
      "scopeRefused": "beta declares a setting of no known kind" }
  ],
  "action": { "plugin": "alpha", "name": "echo", "arguments": { "text": "hi" } },
  "ticks": [40, 80],
  "exit": 0,
  "refuse": { "start": "told to refuse", "started": "will not run on", "tick": 2 },
  "malformedTick": 3,
  "eventQueueCapacity": 2
}
```

- `mode` is `serve` or `action`, and `plugins` a list, possibly empty; both are required. `libraries` is optional.
- A plugin's `name` is lowercase letters, digits and hyphens, once per file, and names it in the record. `directory`,
  `manifest` and `entry` are required. `scope: true` gives it a scope; `scopeRefused` refuses its scope with that
  detail; with neither, its scope opens and offers nothing. `settings` holds texts, numbers and booleans only, its
  config's starting values.
- `services`, given only with `scope: true`, lists the further services the plugin's scope answers (`weivel/scope.h`),
  in order, each `{ "id": <non-empty text>, "kind": <kind> }`, the kind one of `echo`, `undescribed`, `malformed`,
  `unconventional`, `unrevised` and `nullDefinition`, or `{ "kind": "nullId" }` or `{ "kind": "emptyId" }`, which name
  no `id` and are answered under a NULL and an empty id. `nullServiceList: true`, with at least one service, answers
  the list as NULL beside its count. `scopeFirstShape: true` answers the plugin's scope leaving the list empty, as a
  provider writing nothing past `storage` does, so its program is offered the four alone.
- `action` is required in `action` mode and refused in `serve` mode: the plugin by name, the action's `name`, and its
  `arguments`, any JSON, answered as the plan's value tree, kind NONE when absent. `service` and `method`, each a
  text, are answered as the plan's `action_service` and `action_method`, and with either of them `name` may be left
  out, answered as NULL; one of the two without the other, or an empty one, is answered as given, so a vector can
  judge the program refusing that plan. A plan whose `size` cannot hold a member the run sets, from a program
  compiled before it, makes `start` refuse, after recording itself, with a detail saying the program is too old for
  the run; nothing is ever written beyond a plan's size.
- `ticks` are milliseconds after the `now` of the first tick, each later than the one before it: the first tick
  answers `now + ticks[0]`, each later one the first tick's `now` plus the next entry, and once they are spent a tick
  answers none.
- `exit` is the code `stop` answers, 0 when absent, 0 to 255.
- `refuse.start` makes `start` refuse with that detail, after recording itself; `refuse.started` makes `started`
  refuse after recording its outcomes; `refuse.tick`, a number from 1, makes that tick refuse after recording itself.
- `malformedTick`, a number from 1, makes that tick answer, after recording itself, a `has_next` of 2, which
  `weivel/host.h` calls malformed; with `refuse.tick` naming the same tick, the refusal wins.
- `eventQueueCapacity`, a whole number from 0 to 65536, the standard's `WEIVEL_STANDARD_EVENT_QUEUE_CAPACITY_LIMIT`, is
  answered as the plan's `event_queue_capacity`, how many events each subscription to `weivel.events` holds, 0 meaning
  64; absent, the plan answers 0. One other than 0, with a plan whose `size` cannot hold it, makes `start` refuse as for
  a service and method the plan cannot hold; a 0 is the default such a plan reads already, and is accepted.

- `exports` and `imports`, each a list, are answered as the plan's `exports` and `imports` (`weivel/host.h`): an export
  is `{ capabilities: [<capability id>...], endpoint: <text>, secret: <text> }`, at least one capability, and an import
  `{ endpoint: <text>, secret: <text> }`. Each endpoint is answered as the file gives it, the endpoint of the suite's
  platform it wrote there (see [Calls between programs](#calls-between-programs)), and each secret as the bytes of its
  UTF-8 text, which the program judges, not the stub. A plan whose `size` cannot hold them makes `start` refuse as for
  a service and method the plan cannot hold.

- `recordsReleases: true` has the release of every scope recorded; absent, none is.
- `recordsDetails: true` has an outcome's line hold its detail, where the core wrote it, so a vector can judge what the
  user reads; absent, the line says only that there is one.

A file that breaks this shape makes `start` refuse, its detail naming the member.

**What the provider does.** `start` answers the plan: the libraries, then the plugins in the file's order, the mode, and
in `action` mode the action's plugin by its manifest path as the plan names it, and the action's name, service and
method as the file gives them. A second `start` while a run is open,
from a `start` that answered OK until its `stop`, is the caller's mistake: it is recorded and answers MALFORMED. After a
`stop`, or a `start` that did not answer OK, `start` opens a new run, so a suite may run every vector in one process.
`started` records the outcomes and answers OK. `tick` records how it came, answers the next time, and once it has
answered none never answers another. `finished` records how the action ended. `stop` records itself and answers `exit`.
`open` finds the plugin by its manifest path exactly as the plan named it, and answers a scoped plugin a config of its
`settings`, a secrets store that starts empty, paths (`plugin` its directory, `cache` and `config` the directories of
those names in it) and a log, each the plugin's own and none shared with another plugin. For each of a plugin's
`services` it answers, under its id, the plugin's own `stub_host_echo` (`test/stub-host/stub_host_echo.h`), a
definition whose one operation, `plugin_name`, answers the name of the plugin it was made for, so being offered to that
plugin alone is observable: `echo` carries beside it `stub_host_echo_description`, read from the library's own text; `undescribed` carries no description; and
`malformed` carries a copy of that description whose `definition` names a struct it does not hold, which
`weivel_standard_description_check` refuses; `unconventional` carries a copy whose TEXT answer `name` sets an
`element`, which the check refuses at `operations[0].parameters[1].element` while every struct, offset and kind stays
the echo's, so a binding's own reading accepts it and only the check refuses it; `unrevised` carries a copy that
states no revision; `nullDefinition` carries the echo's description beside a NULL definition;
and `nullId` and `emptyId` are echoes under a NULL and an empty id. As every provider must, it writes the list only
within the `size` the consumer handed in. Every call is recorded under
one lock, so a call from another thread, as a blocking `tick` is, never splits a line. Its log writes its record line
synchronously, which a test fixture may and a provider may not, since `log.write` is not blocking
(`weivel/services.h`) and a provider buffers an entry or hands it off.

**`record.txt`.** `start` empties `record.txt` in the directory, then every call appends one line, in the order the
calls were made. A text that is not a name is written as a JSON string, and a value as compact JSON: a record's
members in order, a number in the shortest form that reads back as the same double. The lines are:

| line | written when |
| --- | --- |
| `start` then ` "<argument>"` for each argument after the directory | `start` was called with a readable file |
| `start again` | `start` was called a second time |
| `open <plugin> scoped`, `open <plugin> empty` or `open <plugin> refused` | `open` answered the plugin's scope, an empty one, or refused it; `unknown` for a manifest the plan never named |
| `release <plugin>` | the scope opened for the plugin was released, in a run whose file says `recordsReleases` |
| `log <plugin> <level> "<message>"`, then ` <fields>` when fields were given | the plugin's log wrote an entry; the level is `trace`, `debug`, `info`, `warn` or `error` |
| `set <plugin> "<key>" <value>` | the plugin's config stored a setting |
| `started <count>` | `started` was called with that many outcomes |
| `outcome <plugin> <state> detail` or `... no-detail` | one per outcome, in the order handed in: `activated`, `refused`, `failed`, or `state-<n>`; `detail` when the outcome carried a non-empty detail, the detail itself as a JSON string in a run whose file says `recordsDetails` |
| `tick <n> first`, `tick <n> on-time`, `tick <n> early` or `tick <n> unasked` | the `n`th tick: the first, one whose `now` reached the time the previous tick answered, one that came before it, or one after a tick answered none |
| `joined <id> <state> why <n> was-listed <n>`, then ` detail` or ` no-detail` as an outcome's, then ` "<capability>"` for each | `joined` told a join's state: `connecting`, `listed`, `not-opened`, `ended`, or `state-<n>`; `why` and `was-listed` are the numbers handed in. The stub's `tick` hands out no join, so no vector's record holds it: it is there for the languages' own tests |
| `joined malformed` | `joined` was handed capabilities holding NULL, or a list that is not NULL beside a count of 0 |
| `finished result <value>`, `finished none`, `finished failure` or `finished malformed` | the action answered a value, answered nothing (kind NONE), threw, or `finished` was handed both or neither |
| `stop` | `stop` was called |

**The order the vectors judge.** The vectors judge the record with `equals`, so every order in them is one
`weivel/host.h` states:

- `start`, once, then the plan's libraries loaded in order: a library that will not load ends the run, with no further
  library loaded and no plugin activated, and `stop` is still called, as `weivel/host.h` says of the plan; a `mode`
  other than SERVE or ACTION is malformed and ends the run the same way, before any library is loaded, which no
  vector judges since `stub-host` answers no other mode;
- every scope of the plan opened in its order, before the first activation, and then each plugin activated in that
  order, the next once the activation before it ended; the scope is asked of whichever library the program loaded
  serves a described `weivel.scope`, the library it was started with included, the first loaded winning when two do,
  the library it was started with first, which for these vectors is `stub-host` itself; a plugin whose scope is
  refused is not activated and is told as `refused`, one whose activation throws is told as `failed`, and in both an
  outcome carries a non-empty detail whenever the refusal or the failure carried one; a plugin whose manifest cannot
  be read, or is refused by the program's standard or its core, is not activated either, and gets no scope, the
  program reading and checking a manifest before it opens that plugin's scope as `weivel/host.h` says, and it is told
  as `refused` with the detail saying why, and the plan goes on with the next plugin;
- no plugin is offered `weivel.host` or `weivel.scope`, as `weivel/host.h` says: the program loads and binds a
  library serving either, and a plugin that consumes them finds both absent;
- a library serving `weivel.scope` declares none of `weivel.config`, `weivel.secrets`, `weivel.paths` and
  `weivel.log`, as `weivel/host.h` says; when a loaded library declares one of them for plugins and a plugin's scope
  answers it, that scope cannot be offered, so the plugin is offered none of it and is not activated, its scope
  released, and it is told as `refused` with a detail, and the plan goes on with the next plugin;
- a plugin's further services are offered to it alone, each under its own id, once `weivel_standard_description_check`
  passed its description, as `weivel/scope.h` says, and each stays that plugin's
  own whatever scope is opened after it; a further service under a NULL or empty id, one of the standard's seven ids,
  an id two of them share, an id a loaded library declares for plugins or the manifest of another plugin of the plan
  provides, one with a NULL definition, one with no description, one whose description the check refuses, or a NULL
  list beside a count above zero makes the scope unofferable, so the plugin is offered none of it and is not
  activated, every offer already made withdrawn, its scope released, and it is told as `refused` with a detail, and
  the plan goes on with the next plugin; a scope whose provider leaves the list empty offers the four alone;
- the program runs one event bus (`weivel/event_bus.h` of the standard), its queues holding the plan's
  `event_queue_capacity`. A plugin whose manifest declares any event is offered its own `weivel.events`, made for it
  before its activation and after its scope was offered, and a plugin declaring none is offered none; a scope that
  answers `weivel.events` among its further services is refused as one answering any of the standard's own ids, and a
  loaded library declaring `weivel.events` is withheld from every plugin as `weivel.host` and `weivel.scope` are, so
  the events a plugin is offered are always the bus's own. Being offered `weivel.events` follows from declaring
  events, as being offered the four follows from a scope answering them, whatever the plugin consumes; the plugin
  reaches what it was offered only by consuming the id. An event carries as its publisher the identity of the plugin
  that published it, which in these runs is its import name, since no vector supplies another. A plugin whose
  activation was not ACTIVATED has its events closed as soon as its outcome is known, so its subscriptions hear
  nothing more. The program delivers on its own thread, once at each of four points, each delivery hearing only what
  was queued when it began: after each plugin's activation ended, before the next plugin is activated and before
  `started`; after an action, before `finished` is told; before each tick; and, while it serves, whenever the bus
  wakes it, as it does when a delivery leaves events queued, a tick that is due going first;
- `started`, once, with every plugin's outcome in the plan's order, each plugin of the plan attempted;
- in `serve` mode, `tick` at once after `started` answered OK, and then whenever the time it answered comes: the
  program reads its clock again before each tick and waits again while it still reads before `next`, so no tick of a
  vector is `early`; a `has_next` of neither 0 nor 1 is malformed and ends the run, and `stop` comes next;
- in `action` mode, no tick at all: the action runs, and `finished` is told how it ended; an action whose plugin was
  not activated, or which that plugin does not offer, is told to `finished` as a failure. Which action runs is
  `weivel/host.h`'s rule: with `action_service` and `action_method` both set, the method of that service the plugin
  itself registered, `action_name` unread, so a service another plugin registered, or a method the service does not
  offer, is a failure and never falls back to the entry's actions, and a method that throws is a failure as an action
  that throws is; with neither set, `action_name` among the entry's actions, whatever services the plugin provides;
  with one set and the other not, or either one empty, the plan is malformed and ends the run as a malformed mode
  does, before any library is loaded, so `stop` follows `start` at once;
- once a plugin's scope is open, and before its activation, the program asks the core whether the plugin's `contracts`
  are met (`weivel_supports`), offering `weivel.<language>` at the revision of its own implementation, each service of
  the loaded libraries that it withholds from no plugin at the revision their declarations state, the plugin's scope's
  own services at the revision of their descriptions, and `weivel.events` at the revision of the standard's, whether
  the plugin declares events or not. It opens every scope of the plan, in the plan's order, before the first
  activation, and names to the core every other plugin that is activated or still to come, with what that one is
  offered itself. So the order of the plan decides nothing but for a plugin whose activation fails, and it calls the
  offers complete, so a needed service nobody of the run brings refuses the plugin with the core's detail. A scope
  answering a described service whose description states no revision is refused, since the plugin could not be judged
  by it. A plugin the core refuses is not activated, its scope is released, and it is told as `refused` with a detail,
  and the plan goes on with the next plugin. An optional service offered at an earlier revision than the plugin was
  built with, `weivel.events` among them, is withheld from that plugin alone: a get finds it absent, a list leaves it
  out, a watch hears nothing of it, and a want of it ends with nothing; a service nobody offers is no reason to refuse
  it;
- a plugin's provide of a capability that a loaded library publishes a contract for, under `contracts` in its
  declaration, is refused when the implementation does not offer every operation in the first shape of the contract's
  description but its releases, a release being an operation of the description that answers NOTHING and every other
  one answering a STATUS (`weivel/description.h`), so the operations to offer follow from the description alone and
  never from their names. The refusal's code is `contract-mismatch` and its subject the bare name of the first
  operation to offer, in the order the description lists them, that the implementation does not offer, and the
  capability is not provided: a plugin whose manifest provides it and whose provide was refused has not provided it
  when its activation ends, so the core's check of the activation refuses it and it is told as `failed` with a detail.
  An operation that answers a handle and the operation taking that handle back, as a stream's `next` takes the run its
  `run` answered, are both operations of the implementation itself, so the whole check is made at the provide. An
  implementation offering more than that, a release or an operation the description does not list, is accepted. A
  provide of a capability no loaded library publishes a contract for is never checked against one. An operation past
  the first shape was added by a later revision, so an implementation without it is accepted, and its callers find it
  not offered;
- `stop` last, once, whatever happened: after a refused `started` or `tick`, after the action, and on a stop request.
  The program then exits with the code `stop` answered, 0 to 255, and with 1 when `stop` does not answer OK, which
  no vector judges since `stub-host`'s `stop` always does. When `start` refuses, the program calls nothing else and
  exits non-zero. Before `stop` the program deactivates every plugin it activated and releases every scope it opened,
  which a run recording releases witnesses, and it unloads the libraries after `stop`, which no record line witnesses.

**A stop request.** A program is asked to end a run by a stop request, which it takes through its own interface and,
from its command line, from its platform's terminate signals (SIGINT and SIGTERM on POSIX systems, SIGINT and SIGBREAK
on Windows), as `weivel/host.h` says. What it does depends on when it arrives:

- before `started` is called, activation being one phase, including before `start` answered OK, when the program
  keeps it, it takes effect once `started` has been told the outcome of
  every plugin of the plan, each attempted: `stop` comes next, with no tick and no action;
- during a later call, as during a blocking `tick`, it takes effect once that call returns: `stop` comes next, and no
  further tick;
- while an `action` run's action runs, it takes effect once `finished` has been told how the action ended: `stop` comes
  next.

Once the suite has sent its stop request it writes `stop-sent`, an empty file, in the run directory: in process,
after the program has taken the request, and as a child, after the signal is sent. A vector that holds a step open
follows `{ waitFor: "stop-sent" }` with `{ pause: 200 }`, which covers only a child's signal delivery. A suite never
sends a stop request to a run that has already ended.

A vector only says that the suite sends the program its stop request: a suite may send the signal to the program it
ran as a child, or ask the program it runs in process through that interface.

**A vector's `given`.** `{ stubHost, plugins, arguments?, stopAfter? }`:

- `stubHost` is the `stub-host.json` to write, without any plugin's `entry`. The suite makes a fresh directory, writes
  each plugin's entry and manifest as its own language writes them, at the plugin's `directory` and `manifest`, sets
  each plugin's `entry` to the path of the entry it wrote, relative to the directory, and writes the file;
- `plugins` says what each plugin's entry does, by `name`, in a form every language realises: `activate` is the steps
  its activation runs in order, and `actions` the actions it offers by name. The manifest consumes `weivel.config`,
  `weivel.secrets`, `weivel.paths` and `weivel.log`, so whatever the program offers the plugin under those ids it may
  get, and `weivel.events` beside them when the plugin carries `events`, unless the plugin carries `consumes`, the
  list its manifest consumes instead, each a service id or `{ id, optional }` as a manifest writes it. The manifest's
  `contracts` names `weivel.<language>`, the suite's own language, and every service and capability the manifest
  provides or consumes, each at revision 1 but those the plugin's own `contracts` states otherwise or adds, the key
  `{language}` standing for `weivel.<language>`. A plugin's `events`, when it carries one, is its manifest's `events`
  as written, `{ publishes: [<topic>...], subscribes: [<topic>...] }`, either list optional. A plugin's `provides`,
  when it carries one, maps each service id it provides, namespaced by its `name` as the manifest's `importName`
  (`alpha:accounts` for `alpha`), to that service's methods by name, each method written as an action below is and
  taking the action's arguments as an action does. Its manifest provides those ids, and its activation registers each
  one, an object offering those methods, before it runs its steps. A plugin's `implements`, when it carries one, maps
  each capability id it provides to the operations its implementation offers by name, each written as an action is; no
  vector calls one. Its manifest provides those ids as capabilities, and its activation provides each only at a
  `provide` step naming it. A plugin's `relay`, when it carries one, is `provides` or `consumes`: its manifest
  provides or consumes the capability `stub-host.relay`, and a providing plugin's activation provides the relay below
  before it runs its steps. A step is one of:
  - `{ log: <message> }`, an entry at `info` through `weivel.log`, with no fields;
  - `{ logSetting: <key> }`, the key read through `weivel.config`'s `get` and written at `info` as `<key>=<value>`: a
    text as it is, a number in the shortest form that reads back, a boolean as `true` or `false`, and `none` when the
    get answers none;
  - `{ set: <key>, to: <value> }`, the value stored through `weivel.config`'s `set` as a text, number or boolean;
  - `{ absent: <service id> }`, which throws unless the plugin's get of that id answers nothing;
  - `{ waitFor: <file name> }`, which waits until that file exists in the run directory, yielding to its language's
    event loop where it has one, and throws once the 30-second bound below has passed; a vector holds an activation or
    an action open with it until the suite has sent its stop request;
  - `{ pause: <milliseconds> }`, which waits that long, a whole number from 1 to 10000, in whatever way its language
    waits;
  - `{ throw: <text> }`, which throws an error of that text;
  - `{ callScoped: <service id> }`, which gets that id through its layer and, when the get answers a definition, calls
    its `plugin_name` and writes at `info` through `weivel.log` `<id> answered <name>`, or `<id> absent` when the get
    answers nothing; the program binds the definition through the description it checked, as it binds the four, so
    the call reaches the very definition the plugin's scope answered it;
  - `{ subscribe: <topic>, quiet?: true, onHear?: [<step>...] }`, which subscribes through `weivel.events`: each event
    the subscription hears is written at `info` through `weivel.log` as `heard <plugin> <topic> from <publisher>
    <payload> dropped <n>`, unless `quiet`, and `n` is the event's dropped count; then the `onHear` steps run, in order,
    inside the listener. The payload is `none` for kind NONE and otherwise JSON exactly as ECMAScript's
    `JSON.stringify` writes it: no space anywhere, a record's members in the order the tree holds them, a number as
    `Number.prototype.toString` writes it (`100`, `-0.5`, `1e+21`, `1e-7`, and `0` for negative zero), and a text with
    `"` and `\` escaped, `\b`, `\f`, `\n`, `\r` and `\t` for those five, every other character below U+0020 as
    `\u` and four lowercase hex digits, and every other character as itself. A refused subscribe writes
    `refused subscribe <plugin> <topic>` and the activation goes on;
  - `{ publish: { topic: <topic>, payload?: <value>, times?: <count> } }`, which publishes the payload, any JSON taken
    as a value tree and of kind NONE when absent, `times` times, once when absent; a refused publish writes
    `refused publish <plugin> <topic>` once and publishes no more of them, and the activation goes on;
  - `{ release: <topic> }`, which releases the earliest subscription to that topic the plugin still holds, or writes
    `refused release <plugin> <topic>` when it holds none. A plugin offered no `weivel.events` throws at any of
    these three;
  - `{ provide: <capability id> }`, which provides the plugin's `implements` of that id, an implementation offering
    those operations, through its layer, and writes at `info` through `weivel.log` `provided <capability id>` when the
    provide succeeds, or `refused <code> <subject>` when it is refused, and never throws. Only `contract-mismatch` is a
    code a vector judges, so a language writes any other refusal in whatever form it names it;
  - the relay's steps, each made through the first verified implementation of `stub-host.relay` the plugin reaches,
    which writes `relay absent` at `info` through `weivel.log` when it reaches none and makes no call:
    `{ greet: <name> }` calls `greet`, writing `greeted <text>` on OK, `refused greet <detail>` on REFUSED, and
    releasing the answer or the refusal; `{ count: { from: <n>, to: <n>, read?: <n> } }` calls `count`, then `next`
    `read` times, or until the run ends when `read` is absent, writing `counted` followed by ` <value>` for each count
    read and ` end` once `next` answered the end, and releases the run only once it read the end;
    `{ wait: <ticket> }` calls `wait`, writing `waited <ticket> ok`, `waited <ticket> refused: <detail>`,
    `waited <ticket> refused` with no detail, or `waited <ticket> outcome-unknown` when nobody can say whether the call
    was carried out; `{ waitAndCancel: <ticket> }` calls `wait` as `wait` does while another
    thread calls `cancel` on the same ticket every 10 milliseconds until one answers `cancelled` 1, for at most 10
    seconds, then writes `cancel reached <ticket>`, or `cancel never reached <ticket>`; and `{ awaitWithdrawn: true }`
    writes `relay withdrawn` once the plugin reaches no implementation of `stub-host.relay`, looking every 10
    milliseconds, or `relay still provided` after 10 seconds.

  A library of `stubHost`'s `libraries` may be `{ stubHostDeclaration: <file name> }` instead of a binary and a
  declaration: the suite writes it as the path of the `stub-host` library it runs and the path of that file in
  the `declarations/` its build wrote, so the plan loads `stub-host` a second time under another declaration. Vectors name five:
  `library-declares-log.json`, which declares `weivel.log` as `stub_host_log_definition`, a log that keeps no entry;
  `library-declares-events.json`, which declares that log under `weivel.events`, an id a program withholds;
  `library-declares-a-host-only-service.json`, which declares that log under `stub-host.log` as `hostOnly`; and
  `library-declares-a-contract.json`, which declares that log under `stub-host.log`, an id no plugin consumes, and
  publishes a contract under the capability `stub-host.tally`, `stub_host_tally` of
  `test/stub-host/stub_host_tally.h`, which `stub-host` implements nowhere: `count`, a plain operation; `run`, which answers a `stub_host_tally_run` handle;
  `next`, which takes that handle back; the releases `release_run` and `release_refusal`, where the first shape ends;
  and `last`, which revision 2 added. So an implementation of `stub-host.tally` offers `count`, `run` and `next`, and
  `last` when it was built with revision 2.

  The fourth, `library-publishes-the-relay.json`, declares no service and publishes a contract under the
  capability `stub-host.relay`, `stub_host_relay` of `test/stub-host/stub_host_relay.h`, which `stub-host` implements
  nowhere either. No vector names the last three, which are there for the languages' own tests:
  `library-publishes-two-relays.json` publishes the relay under `stub-host.relay-also` as well,
  `library-serves-no-scope.json` declares `weivel.host` alone and `library-serves-the-scope.json` `weivel.scope` alone. A plugin whose `relay`
  is `provides` provides an implementation of it, and one whose `relay` is `consumes` calls it, as
  [Calls between programs](#calls-between-programs) states.

  A plugin whose `unreadableManifest` is true has its entry written as any other's but its manifest not written at its
  `manifest` path, so the program cannot read it.

  An action is `{ echo: true }`, answering its arguments as they came, `{ answer: <value> }`, answering that value,
  `{ throw: <text> }`, throwing, or `{}`, answering nothing; any of them may carry `steps`, run first in order, so
  `{ steps: [{ log: "working" }, { waitFor: "stop-sent" }], answer: "done" }` logs, waits, then answers, and an action
  of `{ steps: [...] }` alone answers nothing, like `{}`;
- `arguments` are passed to the program after the directory, so it hands `start` the directory and then these;
- `exporter`, when given, is a second run the suite makes first, of the program that exports what this one imports, as
  [Calls between programs](#calls-between-programs) states;
- `stopAfter` is a record line: once `record.txt` holds it, the suite sends the program its stop request and waits for
  the run to end. A line counts once the newline after it is written. A `serve` run that refuses nothing ends no other
  way, so every such vector names one.

The suite runs `<program> <stub-host library> <directory> <arguments...>` as its program takes them, or the same run
through the program's interface, and waits for the run to end. One bound, 30 seconds, holds every wait: a
`stopAfter` line that has not appeared within 30 seconds of the run starting, or a run that has not ended within 30
seconds of its stop request or, without one, of starting, fails the vector. The suite then witnesses:

- `record`, the lines of `record.txt`, exactly as `equals` states;
- `exit`, the program's exit code, exactly; or, where the vector has `exitsNonZero: true`, that the code is not 0.

## The `host/` vectors

- `host/start-hands-its-arguments-and-activates-the-plan-in-order`: the plan lists `gamma`, `alpha`, `beta`, each
  logging `up` as it activates, and the program is given `kit-token`. `start` is handed `kit-token` after the
  directory, each scope is opened and then each plugin activated in the plan's order, not the alphabet's, and
  `started` is told three activations in that order;
- `host/a-plugin-reads-its-own-scoped-config`: `alpha` and `beta` hold different `greeting`s; each reads its own,
  `alpha` stores `seen` and reads it back, and `beta` reads `count` but finds no `seen`, so a scope is the plugin's
  alone and a setting stored by one never reaches the other;
- `host/a-refused-scope-quarantines-that-plugin-alone`: `beta`'s scope is refused, so `beta` never activates and is
  told as `refused` with a detail, while `alpha` before it and `gamma` after it activate;
- `host/an-activation-that-throws-is-told-as-failed`: `alpha` throws after logging, and is told as `failed` with a
  detail, while `beta` after it activates;
- `host/a-plugin-without-a-scope-is-offered-nothing`: `alpha`'s scope opens empty, and its activation, which throws if
  any of the four standard ids answers it something, succeeds;
- `host/tick-is-called-at-each-time-it-answered`: the ticks answer 40 and 80 milliseconds after the first, and the
  program calls each no earlier than answered; after the third tick answered none, no tick comes before the stop
  request;
- `host/an-action-runs-and-its-result-reaches-finished`: `alpha`'s `echo` answers its arguments, which reach
  `finished` as the value the plan carried, with no tick in the run;
- `host/an-action-answering-nothing-reaches-finished-as-none`: an action that answers nothing reaches `finished` as a
  value of kind NONE, never as NULL or a failure;
- `host/a-throwing-action-reaches-finished-as-a-failure`: a throwing action reaches `finished` as a failure;
- `host/stop-answers-the-exit-code`: `stop` answers 7, and the program exits with 7;
- `host/a-stop-request-stops-cleanly-while-a-tick-waits`: the next tick is ten minutes away when the stop request
  comes, and the program calls `stop` once, ticks no more and exits 0;
- `host/a-refused-start-calls-nothing-else`: `start` refuses, so nothing else is called, `stop` included, and the
  program exits non-zero;
- `host/a-refused-started-still-stops`: `started` refuses, so the program calls `stop` at once, without a tick, and
  exits with the code it answered;
- `host/a-refused-tick-still-stops`: the first tick refuses, so the program calls `stop` at once, ticks no more, and
  exits with the code `stop` answered, 3;
- `host/an-unreadable-manifest-is-refused-and-the-rest-activate`: `alpha`'s manifest is not written, so `alpha` is told
  as `refused` with a detail, no scope is opened for it, and `beta` after it activates;
- `host/a-plan-library-that-will-not-load-still-stops`: the plan's one library names a binary that does not exist, so
  the program activates nothing, calls `stop` at once and exits with the code it answered, 4;
- `host/a-stop-request-during-activation-waits-for-started`: the stop request comes while `alpha`'s activation waits for
  `stop-sent`, and `beta` still activates, `started` is told both outcomes, and `stop` follows with no tick;
- `host/a-malformed-next-ends-the-run`: the first tick answers a `has_next` of 2, so the program calls `stop` next,
  ticks no more and exits with the code `stop` answered, 6;
- `host/a-stop-request-during-an-action-waits-for-finished`: the stop request comes while `alpha`'s action waits for
  `stop-sent`, and `finished` is told its result before `stop`;
- `host/a-plugin-is-offered-no-scope-or-host-service`: `alpha`'s manifest consumes the four standard ids and
  `weivel.scope` and `weivel.host` too, and its activation finds both of those absent, then logs `up` through its scope;
- `host/a-library-declaring-a-standard-id-makes-the-scope-unofferable`: the plan's one library is `stub-host` under
  `library-declares-log.json`, so `alpha`'s scope, which answers a log, cannot be offered: `alpha` is told as
  `refused` with a detail and never activates, while `beta` after it, whose scope opens empty, activates.
- `host/an-action-calls-a-method-of-a-service-its-plugin-provides`: the plan names `alpha`'s service `alpha:accounts`
  and its method `login`, which logs `login` and answers its arguments, and those reach `finished`; the entry's own
  `login` action, which answers something else, never runs;
- `host/a-throwing-method-reaches-finished-as-a-failure`: the method the plan names throws, and reaches `finished` as
  a failure, though the plan also names the entry's action `login`, which answers;
- `host/a-service-another-plugin-provides-reaches-finished-as-a-failure`: the plan names `alpha` and the service
  `beta:accounts`, which `beta` registered, so `alpha` does not provide it: `finished` is told a failure, and neither
  `beta`'s method nor `alpha`'s own `login` action runs;
- `host/a-method-the-service-does-not-offer-reaches-finished-as-a-failure`: the plan names the method `logout` of a
  service offering only `login`, and `finished` is told a failure even though the entry offers an action `logout`;
- `host/an-action-named-alone-runs-the-entrys-action-beside-a-provided-service`: the plan names only `login`, so the
  entry's action `login` runs and its answer reaches `finished`, though the plugin's service has a method `login` too;
- `host/a-plan-naming-a-service-without-a-method-is-malformed`: the plan sets `action_service` alone, so the run ends
  before anything is loaded: `stop` follows `start`, and the program exits with the code it answered, 5;
- `host/a-plan-naming-a-method-without-a-service-is-malformed`: the same with `action_method` alone.
- `host/a-method-of-a-service-no-plugin-registered-reaches-finished-as-a-failure`: the plan names `alpha:missing`,
  which no plugin registered, and `finished` is told a failure, the entry's own `login` action never running;
- `host/a-method-run-whose-plugin-was-not-activated-reaches-finished-as-a-failure`: `alpha`'s scope is refused, so it
  is never activated, and the method the plan names reaches `finished` as a failure;
- `host/a-plan-naming-an-empty-service-is-malformed`: `action_service` is the empty text beside a method, so the run
  ends as a malformed plan does, `stop` following `start`, exit 5;
- `host/a-malformed-plan-loads-none-of-its-libraries`: the plan sets `action_service` alone and carries `stub-host`
  under `library-declares-log.json` as a library; the run ends with `stop` after `start`, exit 5. No record line
  witnesses a library loading, since a program need call nothing of a library as it loads it, so the vector judges
  that a plan carrying a library still ends at once with nothing activated, and the load itself is not witnessed.

- `host/a-scope-service-answers-its-plugins-name`: `alpha`'s scope answers an `echo` under `stub.echo`, and its
  activation's call through that id answers `alpha`;
- `host/a-plugin-given-no-scope-service-cannot-resolve-it`: `alpha` is given `stub.echo` and `beta`, scoped and
  consuming the same id, is given none, so `beta`'s get of it answers nothing;
- `host/two-plugins-given-one-id-each-hear-their-own-name`: `alpha` and `beta` are each given an `echo` under
  `stub.echo`, and each hears its own name through it;
- `host/a-scope-service-under-a-standard-id-refuses-its-plugin`: `alpha`'s scope answers an `echo` under
  `weivel.config`, so `alpha` is told as `refused` with a detail and never activates, while `beta` after it
  activates;
- `host/a-scope-service-under-a-withheld-standard-id-refuses-its-plugin`: `alpha`'s scope answers an `echo` under
  `weivel.host`, an id no definition of the four holds, so only the refusal of the standard's own ids stands between
  it and the offer, with the same outcome;
- `host/a-scope-service-id-given-twice-refuses-its-plugin`: `alpha`'s scope answers two services under `stub.echo`,
  with the same outcome;
- `host/a-scope-service-without-a-description-refuses-its-plugin`: `alpha`'s scope answers an `undescribed` service,
  with the same outcome;
- `host/a-scope-service-whose-description-fails-the-check-refuses-its-plugin`: `alpha`'s scope answers a `malformed`
  service, with the same outcome;
- `host/a-scope-service-whose-description-breaks-only-a-convention-refuses-its-plugin`: `alpha`'s scope answers an
  `unconventional` service, with the same outcome, which a program binding a description it never checked would not
  reach;
- `host/a-library-declaring-a-scope-service-id-makes-the-scope-unofferable`: the plan's one library is `stub-host`
  under `library-declares-a-contract.json`, which declares `stub-host.log`, and `alpha`'s scope answers an `echo`
  under that id, with the same outcome;
- `host/a-scope-service-under-a-null-id-refuses-its-plugin`, `host/a-scope-service-under-an-empty-id-refuses-its-plugin`
  and `host/a-scope-service-with-a-null-definition-refuses-its-plugin`: `alpha`'s scope answers a `nullId`, an
  `emptyId` and a `nullDefinition` service, each with the same outcome;
- `host/a-null-scope-service-list-beside-a-count-refuses-its-plugin`: `alpha`'s scope answers its list as NULL beside
  a count of one, with the same outcome;
- `host/a-plugin-providing-a-foreign-id-is-refused-and-costs-no-other-its-scope`: `gamma`'s manifest provides
  `kit.echo`, outside its own namespace, which the scopes of `alpha` and `beta` answer. The program loads each
  manifest with a list of no well-known ids, so rule V2 refuses `gamma`, it gets no scope and counts nowhere, and the
  other two activate;
- `host/a-scope-service-under-an-id-a-later-plugin-provides-refuses-its-plugin`: as the next, with `alpha` before
  `gamma`, whose manifest alone says what it provides;
- `host/a-scope-service-under-an-id-another-plugin-provides-refuses-its-plugin`: `gamma`, activated first, provides
  `gamma:accounts`, and `alpha`'s scope answers an `echo` under that id, so `alpha` is told as `refused` with a detail
  while `gamma` before it and `beta` after it activate;
- `host/a-refused-scope-withdraws-the-services-it-already-offered`: `alpha`'s scope answers an `echo` under `kit.echo`
  and then a `nullDefinition` service, so its first service is offered before the second refuses the scope; `alpha` is
  told as `refused` with a detail, its scope released at once, and `beta` after it activates. That the offer was
  withdrawn before the release is each program's own test;
- `host/a-scope-service-answers-its-own-plugin-after-another-scope-opened`: in `action` mode `alpha` and `beta` are
  each given an `echo` under `stub.echo`, and `alpha`'s action, run once both scopes opened, still hears `alpha`;
- `host/a-scope-leaving-its-list-empty-offers-the-four-alone`: `alpha`'s scope is answered with its list left empty,
  so `alpha` reads its `greeting` through `weivel.config` and finds `stub.echo` absent.

## The `host/events/` vectors

Each runs plugins that declare events in their manifests and subscribe, publish and release at the steps above, so the
record shows what each listener heard, from whom, with what dropped count, and at which point of the run.

- `host/events/an-event-reaches-a-subscriber-with-its-publisher`: `alpha` subscribes to `beta.said`, `beta` publishes a
  record on it, and `alpha` hears it from `beta` once `beta`'s activation ended, before `started`;
- `host/events/an-undeclared-publish-and-subscribe-are-refused-and-the-run-goes-on`: `alpha` publishes on and
  subscribes to `beta.said`, which its manifest does not declare, and each is refused while its activation goes on;
- `host/events/a-plugin-declaring-no-events-is-offered-none`: `alpha` consumes `weivel.events` and declares no event,
  so its get of it answers nothing;
- `host/events/one-publishers-events-are-heard-in-the-order-published`: `beta` publishes 1, 2 and 3 and `alpha` hears
  them in that order;
- `host/events/a-full-queue-drops-its-oldest-and-the-next-event-counts-them`: with a capacity of 2, `beta` publishes 1,
  then 2 twice, then 3, so the two oldest are dropped: `alpha` hears 2 carrying a dropped count of 2, then 3 carrying
  none;
- `host/events/a-released-subscription-hears-nothing-more`: `alpha` subscribes and releases before `beta` publishes,
  so it hears nothing, and a second release finds no subscription to release;
- `host/events/a-subscriber-activated-after-the-publish-hears-nothing`: `alpha` publishes before `beta` subscribes, and
  nothing is replayed to `beta`;
- `host/events/a-scope-answering-weivel-events-refuses-its-plugin`: `alpha`'s scope answers an `echo` under
  `weivel.events`, so `alpha` is told as `refused` with a detail while `beta` after it activates;
- `host/events/an-event-an-action-publishes-is-heard-before-finished`: `alpha`'s action publishes on a topic it
  subscribes to, and its listener hears it after the action, before `finished` is told;
- `host/events/a-plugin-whose-activation-fails-hears-nothing`: `alpha` subscribes and then throws, so its events are
  closed with its failed activation and it hears nothing of what `beta` publishes after it;
- `host/events/listeners-publishing-to-each-other-do-not-hold-back-a-tick`: `alpha`'s two quiet listeners publish to
  each other without end, so the bus keeps waking the serving program, and the second tick still comes on time;
- `host/events/an-event-is-heard-once-the-activation-that-published-it-ended`: `beta` publishes and `alpha` hears it
  before `gamma` is activated, so a delivery follows each activation, not only the last;
- `host/events/a-library-declaring-weivel-events-is-withheld-and-the-bus-answers`: the plan loads `stub-host` under
  `library-declares-events.json`, and `alpha`, which declares events, still subscribes and publishes through the bus's
  own `weivel.events` and hears its event;
- `host/events/a-payload-is-heard-as-json`: a record holding escapes, `null`, numbers in every form above and a list,
  then `null` itself, then no payload at all, each heard as the writer above writes it;
- `host/events/an-action-is-followed-by-one-delivery`: the delivery after an action hears `alpha.ping`, whose listener
  publishes `alpha.pong`, and no second delivery comes before `finished`, so `pong` is never heard;
- `host/events/an-event-a-listener-publishes-is-heard-on-a-later-delivery`: `alpha`'s listener for `alpha.ping`
  publishes `alpha.pong`, whose listener publishes `alpha.done`. `ping` is heard after the activation, `pong`,
  published during that delivery, on the delivery before the first tick, and `done`, published during that one, on the
  delivery the bus wakes the serving program for, after the tick answered none.

## The `host/contract/` vectors

Each runs one plugin, `alpha`, whose activation provides `stub-host.tally` at a `provide` step and then logs `up`, so
the record shows the provide's outcome and that the activation went on past it. Each refusal vector's outcome is
`failed`, since `alpha`'s manifest provides the capability its refused provide never provided, and each accepted
one's is `activated`.

- `host/contract/an-implementation-offering-every-operation-is-accepted`: with `library-declares-a-contract.json`
  loaded, `alpha` offers `count`, `run` and `next` and none of the releases, and the provide succeeds;
- `host/contract/an-implementation-missing-an-operation-is-refused-at-provide`: `alpha` offers `run` and `next` but
  not `count`, and the provide is refused as `contract-mismatch` with the subject `count`;
- `host/contract/an-implementation-lacking-next-is-refused-at-provide`: `alpha` offers `count` and `run`, which
  answers a run, but not `next`, which reads it, and the provide is refused as `contract-mismatch` with the subject
  `next`: reading a stream is an operation of the implementation, checked at the provide like any other;
- `host/contract/the-first-missing-operation-the-description-lists-is-named`: `alpha` offers `run` alone, missing both
  `count` and `next`, and the provide is refused as `contract-mismatch` with the subject `count`, the first the
  description lists, never `next`;
- `host/contract/an-implementation-offering-more-than-the-contract-is-accepted`: `alpha` offers `count`, `run` and
  `next`, the release `release_run`, and `reset`, which the description does not list, and the provide succeeds;
- `host/contract/a-capability-no-loaded-library-publishes-is-provided-unchecked`: the plan loads no library, so
  nothing publishes `stub-host.tally`, and `alpha`'s implementation offering `count` alone is provided.
- `host/contract/an-implementation-lacking-only-an-appended-operation-is-accepted`: `alpha` offers `count`, `run` and
  `next` and not `last`, which lies past the first shape, so its provide succeeds.

## The `host/supports/` vectors

These hold that a program asks about every plugin before it activates it. `beta`, which follows `alpha` where there is
one, always activates. 4294967295 stands for a revision nobody has reached.

- `host/supports/a-plugin-built-with-a-later-revision-of-its-language-is-refused`: `alpha` was built with a later
  `weivel.<language>` than the program implements, so it is told as `refused` and never logs;
- `host/supports/a-plugin-built-with-a-contract-nobody-offers-is-refused`: `alpha` names another language's contract and
  not the program's, which nobody offers;
- `host/supports/a-plugin-needing-a-later-revision-of-a-scope-service-is-refused`: `alpha` needs a later `weivel.config`
  than its scope answers, and the scope is released before `beta`'s opens;
- `host/supports/a-plugin-needing-a-later-revision-of-its-further-service-is-refused`: the same for an `echo` its scope
  answers under `alpha.echo`, whose revision its description alone states;
- `host/supports/a-plugin-built-with-the-revisions-offered-activates`: every contract `alpha` names is offered at its
  revision, so it activates;
- `host/supports/an-optional-service-at-an-earlier-revision-is-absent`: `alpha` consumes `weivel.config` as an option
  and was built with a later revision, so it activates and its get answers nothing;
- `host/supports/a-plugin-needing-a-service-nobody-offers-is-refused`: `alpha` needs `kit.absent`, and its outcome
  says it is not offered;
- `host/supports/a-plugin-needing-a-service-offered-only-under-its-next-contract-is-refused`: `alpha` needs
  `alpha.echo` and its scope answers `alpha.echo.2`, which its outcome names;
- `host/supports/a-plugin-needing-a-service-a-later-plugin-provides-activates`: `beta`, later in the plan, provides what
  `alpha` needs, so `alpha` activates before it;
- `host/supports/a-plugin-needing-a-later-revision-of-another-plugins-service-is-refused`: the revision is the one
  `beta` was built with;
- `host/supports/a-plugin-needing-a-service-of-a-refused-plugin-is-refused`: `beta` comes first and is refused, so
  nobody brings what `alpha` needs;
- `host/supports/a-plugin-before-a-provider-that-lacks-its-own-need-is-refused` and
  `host/supports/a-plugin-after-a-provider-that-lacks-its-own-need-is-refused`: `beta` provides what `alpha` needs and
  is refused itself for a need nobody meets, so `alpha` is refused in either order;
- `host/supports/a-plugin-listed-twice-still-provides-what-another-needs`: a second entry of one plugin is refused and
  the first still brings its service;
- `host/supports/a-plugin-needing-a-host-only-service-is-refused` and
  `host/supports/a-host-only-service-is-absent-for-a-plugin-wishing-for-it`: the plan loads `stub-host` under
  `library-declares-a-host-only-service.json`, and `stub-host.log` is there for neither plugin: the one that needs
  it is refused as if nobody offered it, the one that wishes for it activates and finds none;
- `host/supports/a-host-only-service-loads-after-a-library-serving-plugins-its-id` and
  `host/supports/a-host-only-service-loads-before-a-library-serving-plugins-its-id`: another library declares the same
  id for plugins, so both load in either order and `alpha`, which needs it, activates;
- `host/supports/an-optional-service-nobody-offers-is-absent`: `alpha` consumes `kit.absent` as an option, which nobody
  offers, and activates;
- `host/supports/a-plugin-needing-a-later-revision-of-its-events-is-refused` and
  `host/supports/a-plugin-wishing-for-a-later-revision-of-its-events-runs-without-them`: the same for `weivel.events`,
  which `alpha` declares events for in both;
- `host/supports/a-plugin-needing-a-later-revision-of-a-librarys-service-is-refused` and
  `host/supports/a-plugin-wishing-for-a-later-revision-of-a-librarys-service-runs-without-it`: the same for the
  `weivel.log` a loaded library serves `alpha`, whose own scope is empty;
- `host/supports/a-scope-service-stating-no-revision-refuses-the-plugin`: `alpha`'s scope answers an `unrevised`
  service, so nothing could be judged by it.

## Calls between programs

A `host` vector with an `exporter` runs two programs of the language against `stub-host`, each a run as above in a
directory of its own: the exporting program first, from the `exporter`'s `{ stubHost, plugins, arguments?, readyAfter,
stopAfter? }`, then the program the vector witnesses, which imports from it. Its `then` holds the exporter's `record`
and `exit`, or `exitsNonZero`, under `exporter`, beside the witnessed program's own.

- The suite starts the program it witnesses only once the exporter's record holds its `readyAfter` line. It sends the
  exporter its stop request once the exporter's record holds its own `stopAfter` line, when it names one, and otherwise
  once the witnessed program ended, and waits for the exporter to end before it witnesses either. The bound of 30
  seconds holds each of those waits.
- Each run loads a `stub-host` of its own, since the stub keeps one run open at a time: a child process does so by
  itself, and in one process the suite runs the exporter against a copy of the library and its `library.json` at
  another path, kept loaded as `stub-host` is.
- An `endpoint` of `stubHost`'s `exports` and `imports` is a name, lowercase letters, digits and hyphens, and the suite
  writes in its place, in both runs alike, an endpoint of its platform unique to the vector's run: on Windows a local
  pipe name, `\\.\pipe\` then a name of its own; on Linux and macOS the socket path `<directory>/<name>` in a
  directory it makes for the run, of the user's alone and short enough for a socket's path, as `mkdtemp` makes
  `/tmp/weivel-kit-XXXXXX`, and removes once both programs ended.

**The relay.** An implementation of `stub-host.relay` answers as follows, so every language's plugin answers alike; the
plugin's name is its manifest's import name:

- `greet` answers the greeting `hello <name> from <plugin>`, or, for the empty name, REFUSED with the detail
  `<plugin> greets no one nameless`;
- `count`, which the contract marks blocking, answers a run of the counts from `from` up to, and not including, `to`;
  `next` answers the next of them with `ended` 0, and 0 with `ended` 1 once none is left; `release_run` writes
  `released run <from> <to>` at `info` through the plugin's `weivel.log`;
- `wait` writes `waiting <ticket>` the same way before the wait is in flight, then waits until a `cancel` of the ticket
  reaches it, and answers REFUSED with the detail `ticket <ticket> was cancelled`; until the plugin is deactivated,
  `the provider stopped`; or for at most 10 seconds, `ticket <ticket> was never cancelled`;
- `cancel` answers `cancelled` 1 when a wait on the ticket is in flight, ending it and writing `cancelled <ticket>` once
  it has, and 0, ending nothing, otherwise. The header tags it `@cancels wait`, so when a connection ends while the
  exporting program serves a `wait` across it, the program runs `cancel` with that wait's ticket, which ends the wait
  at once (the standard's `docs/descriptions.md`, "What a dropped connection cancels");
- each release frees what it is handed, and a refusal's `fix` is the implementation's own.

**What crosses** between the two programs, the list, a call's and a release's payload and an answer, is the wire's,
defined in the standard's `docs/wire.md` ("The frames between two host programs") beside the frame and the codec, so
every language's export and import write and read it alike.

An import waits at most five seconds for the list, refuses one of another wire version, and imports no entry whose
contract no library it loaded publishes, or whose fingerprint differs from that library's; an import refused, broken
or not listed in time is left out, and the run goes on. It stands one mirror plugin for each provider the list names,
with that provider's import name and identity, providing each capability the list names for it, and each operation of
a mirror blocks until its answer comes. When the connection ends it fails every call still waiting as its binding
fails a call, REFUSED with a detail for an operation taking a refusal, and releases every mirror, so its holders hear
it revoked. An export serves only what its plan exports, never a mirror; makes each operation the description lists as
blocking on a thread of its own, and each other one, a release or `cancel` among them, as it reads it, so a `cancel`
reaches a call in flight; releases every handle a connection holds when the connection ends; and never calls into a
provider whose plugin is no longer active, dropping what such a provider answers without its release.

## The `host/wire/` vectors

Each runs `alpha`, whose `relay` is `provides`, in the exporting program, which exports `stub-host.relay` at the
endpoint `relay` and is ready once its record holds `tick 1 first`, and `beta`, whose `relay` is `consumes`, in the
program witnessed, which imports from that endpoint; both load `stub-host` under `library-publishes-the-relay.json`, and
both hold the same secret but in the last vector.

- `host/wire/a-mirror-provider-answers`: `beta` greets `beta` and is greeted `hello beta from alpha`, then greets no one
  and is refused with `alpha`'s detail, so an answered struct and a refusal both cross;
- `host/wire/a-stream-is-read-to-its-end`: `beta` reads the counts from 1 to 4 to their end and releases the run, which
  `alpha` hears released;
- `host/wire/a-cancel-reaches-a-blocking-call-in-flight`: `beta` waits on ticket 7 while it cancels the ticket from
  another thread, and the cancel reaches the wait in flight, which answers it was cancelled;
- `host/wire/the-provider-closing-fails-a-pending-call-and-withdraws-the-mirror`: `beta` waits on ticket 9, the exporter
  is stopped once `alpha` writes `waiting 9`, and the outcome of the wait is unknown to `beta`, since the call left and
  no answer came, after which `beta` reaches no relay;
  the exporter's run ends the connection before it deactivates `alpha`, so the wait it serves is cancelled first;
- `host/wire/a-dropped-connection-cancels-the-wait-it-serves`: `beta` waits on ticket 11 and the exporter is stopped
  once `alpha` writes `waiting 11`; the connection's end runs `cancel` on the wait `alpha` serves, which writes
  `cancelled 11` and answers at once, before the exporter deactivates `alpha` and stops, while `beta`, whom that
  answer cannot reach any more, is told the outcome is unknown;
- `host/wire/a-dropped-connection-releases-its-handles`: `beta` reads one count of a run and keeps the run, and `alpha`
  hears it released once the program `beta` ran in ended;
- `host/wire/a-wrong-secret-imports-nothing`: the import's secret is not the export's, so the program witnessed imports
  nothing and `beta` reaches no relay.
