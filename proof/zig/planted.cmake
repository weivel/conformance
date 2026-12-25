# What each fault of proof/build.cmake puts where, and the file it stands in.
set(members_file src/table.zig)
set(members_right "    detail: ?Text,\n    fix: ?Text,\n")
set(members_wrong "    fix: ?Text,\n    detail: ?Text,\n")
set(functions_file src/words.zig)
set(functions_right ".begins = begins,\n    .ends = ends,\n")
set(functions_wrong ".begins = ends,\n    .ends = begins,\n")
