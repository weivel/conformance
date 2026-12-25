# One library in several languages

`proof/` shows that a library is written in any language that compiles to machine code, without C and without a C
compiler, and that whoever calls it cannot tell. The same small service, `example.words`, stands there once for each
folder, written by hand in that folder's language, and every one carries the same text, `proof/words.contracts`. A
folder is an example for whoever writes a library in its language, and no list of languages: another folder is another
proof, and `weivel-purity` lets any language stand in a folder of `proof/` in the kit and nowhere else
([checks.md](checks.md)).

## What the service covers

Its operations take and answer a number of each width, texts, an enum's number, a struct that is answered and released,
an array of structs handed in, an array in an answer, a refusal with its reason and its fix, and a table handed in and
called back. One struct it answers and the table handed in have each grown past their first shape, so every folder shows
how a caller built before that is served.

## What judges it

`proof/build.cmake` builds one folder by the folder's own `build.cmake`, as its author would, and leaves what a user
gets: the shared library with its `library.json`. `proof/judge.cmake` then goes the author's way:

1. `weivel-library check`, which compares the library, its text and its declaration.
2. The layout test. Each folder has a small program printing where its compiler put every member and function, and the
   list must be the one `weivel-library layout` computes from the text.
3. `weivel-library call`, which calls every operation as `proof/words.calls` says and compares the answers: one file
   for every language, run for a caller of today, for one built before the contract grew, and for a newer one.

Then `proof_check <library.json> <library>` stands where a stranger's host does. It is a C program with no header of the
service and is not told which language it calls. It opens the library, reads the text, binds the table and calls it with
the standard's public functions alone, so it shows they are enough. It shares nothing with `weivel-library`, so a fault
of that tool in opening or reading cannot hide one here. It also holds two answers at once, which a file of calls cannot.

What each can find is proven by planting a fault in a copy of the folder's sources:

| planted | found by |
|---|---|
| two members of one struct in each other's place | the layout test, after the check passed |
| two functions of one shape in each other's place | the calls alone |
| two arguments of one kind in each other's place in the text | the calls alone |
| the text of an earlier build, one operation short | the check, and `proof_check` refuses it too |

None of them finds a release that leaves its memory unfreed, which takes a tool that watches memory.

## Building them

`PROOF_LANGUAGES` names the folders to build, `c` unless it says more:

```
cmake -S . -B build "-DPROOF_LANGUAGES=c;rust;zig"
cmake --build build --config Debug
ctest --test-dir build -C Debug -R ^proof_
```

- `c` is held to the text by one more test: `weivel-describe` makes the very same text of its header.
- `rust` needs `cargo`, and takes the toolchain its folder pins. On Windows only Cargo's folder is on the path while it
  builds, so a C compiler is not. On Linux and macOS `rustc` links through `cc`, and compiles no C. One operation panics
  inside on purpose, and the caller gets the refusal every other library answers.
- `zig` needs nothing: its build downloads one pinned release into the build folder, checks its hash, and runs with only
  that folder on the path. A panic in Zig ends the program and cannot be caught, so its library answers statuses.
