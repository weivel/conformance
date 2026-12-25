The words service in Zig, without the C library. `build.zig` builds the library and its layout program; in `src`, `table.zig` holds the structs laid out as C does, `words.zig` the operations, the table and the two exported functions, and `layout.zig` prints every offset. `@embedFile` carries the text.

<!-- generated: source-children -->
- [build.cmake](../../../../proof/zig/build.cmake) - builds the library as its author does
- [planted.cmake](../../../../proof/zig/planted.cmake) - the two faults planted in a copy of these sources
<!-- end generated -->
