# What each fault of proof/build.cmake puts where, and the file it stands in.
set(members_file src/table.rs)
set(members_right "    pub detail: *const c_char,\n    pub fix: *const c_char,\n")
set(members_wrong "    pub fix: *const c_char,\n    pub detail: *const c_char,\n")
set(functions_file src/lib.rs)
set(functions_right "    begins,\n    ends,\n")
set(functions_wrong "    begins: ends,\n    ends: begins,\n")
