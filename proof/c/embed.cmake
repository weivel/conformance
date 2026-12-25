# -DTEXT=<text> -DOUTPUT=<C source> writes the text's bytes and a NUL as `words_text`.
file(READ ${TEXT} bytes HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," bytes "${bytes}")
file(WRITE ${OUTPUT} "extern const char words_text[];\nconst char words_text[] = {${bytes}0};\n")
