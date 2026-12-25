The words service in C: its header is the only one of the service there is, and `weivel-describe` makes the text of it.

<!-- generated: source-children -->
- [CMakeLists.txt](../../../../proof/c/CMakeLists.txt) - the library and its layout program
- [build.cmake](../../../../proof/c/build.cmake) - builds the library as its author does
- [embed.cmake](../../../../proof/c/embed.cmake) - writes the text into a C source as bytes
- [layout.c](../../../../proof/c/layout.c) - prints every offset by `offsetof`
- [planted.cmake](../../../../proof/c/planted.cmake) - the two faults planted in a copy of these sources
- [words.c](../../../../proof/c/words.c) - the operations, the table and the two exported functions
- [words.h](../../../../proof/c/words.h) - the contract as C declares it
<!-- end generated -->
