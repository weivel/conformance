# What each fault of proof/build.cmake puts where, and the file it stands in.
set(members_file words.h)
set(members_right "    const char *detail;\n    const char *fix;\n")
set(members_wrong "    const char *fix;\n    const char *detail;\n")
set(functions_file words.c)
set(functions_right "                                  begins,\n                                  ends,\n")
set(functions_wrong "                                  ends,\n                                  begins,\n")
