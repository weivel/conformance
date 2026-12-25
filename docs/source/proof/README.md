One small library written once in each folder from one text, `words.contracts`, and judged by one program that never learns the language; [the proof doc](../../proof.md) says what is proven and how it is built. `words.contracts` and `library.json` are the same for every folder.

<!-- generated: source-children -->
- [CMakeLists.txt](../../../proof/CMakeLists.txt) - the folders to build, each as it is and with each planted fault, and their tests
- [build.cmake](../../../proof/build.cmake) - builds one folder from a copy, plants a fault, and shows that no C compiler is on the path
- [c/](c/) - the library in C
- [check.c](../../../proof/check.c) - calls every operation by its name in the text and compares the answers
- [header_check.cmake](../../../proof/header_check.cmake) - holds the C header to the text
- [judge.cmake](../../../proof/judge.cmake) - the check, the layout test and the calls, in the order an author has them
- [rust/](rust/) - the library in Rust
- [zig/](zig/) - the library in Zig
<!-- end generated -->
