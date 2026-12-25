# One library in several languages

`proof/` shows that a library is written in any language that compiles to machine code, without C and without a C
compiler, and that whoever calls it cannot tell. The same small service, `example.words`, stands there once for each
folder, written by hand in that folder's language, and every one carries the same text, `proof/words.contracts`. A
folder is an example for whoever writes a library in its language, and no list of languages: another folder is another
proof, and `weivel-purity` lets any language stand below `proof/` in the kit and nowhere else ([checks.md](checks.md)).

## What the service covers

Its operations take and answer a number of each width, texts, an enum's number, a struct that is answered and released,
an array of structs handed in, an array in an answer, a refusal with its reason and its fix, and a table handed in and
called back.

## What judges it

`proof/build.cmake` builds one folder by the folder's own `build.cmake`, as its author would, and leaves what a user
gets: the shared library with its `library.json`. `proof/judge.cmake` then goes the author's way:

1. `weivel-library check`, which compares the library, its text and its declaration.
2. The layout test. Each folder has a small program printing where its compiler put every member and function, and the
   list must be the one `weivel-library layout` computes from the text.
3. `proof_check <folder>`, a C program with no header of the service. It finds each operation, struct and member by its
   name in the text, calls all of them, and compares the answers. It is not told which language it calls.

What each can find is proven by planting a fault in a copy of the folder's sources. Two members of one struct in each
other's place pass the check and fail the layout test. Two functions of one shape in each other's place pass both and are
found by the calls alone, which is why an author needs a test that calls everything.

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
