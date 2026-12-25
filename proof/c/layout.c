/** Prints where this library's compiler put each member and function, as `weivel-library layout` writes them. */
#include <stdio.h>

#include "words.h"

#define PRINT_STRUCT(type) printf("struct %s %u\n", #type, (unsigned)sizeof(type))
#define PRINT_MEMBER(type, member)                                                                                    \
    printf("member %s %s %u %u\n", #type, #member, (unsigned)offsetof(type, member),                                  \
           (unsigned)sizeof(((type *)0)->member))
#define PRINT_OPERATION(type, operation) printf("operation %s %s %u\n", #type, #operation, (unsigned)offsetof(type, operation))

static void print_answers(void) {
    PRINT_STRUCT(words_count);
    PRINT_MEMBER(words_count, size);
    PRINT_MEMBER(words_count, words);
    PRINT_MEMBER(words_count, longest);
    PRINT_MEMBER(words_count, lengths);
    PRINT_MEMBER(words_count, length_count);
    PRINT_MEMBER(words_count, storage);
    PRINT_MEMBER(words_count, shortest);
    PRINT_STRUCT(words_weight);
    PRINT_MEMBER(words_weight, narrow);
    PRINT_MEMBER(words_weight, wide);
    PRINT_MEMBER(words_weight, negative);
    PRINT_MEMBER(words_weight, real);
    PRINT_MEMBER(words_weight, place);
    PRINT_MEMBER(words_weight, name);
    PRINT_STRUCT(words_refusal);
    PRINT_MEMBER(words_refusal, size);
    PRINT_MEMBER(words_refusal, detail);
    PRINT_MEMBER(words_refusal, fix);
    PRINT_MEMBER(words_refusal, storage);
}

static void print_tables(void) {
    PRINT_STRUCT(words_table);
    PRINT_MEMBER(words_table, size);
    PRINT_MEMBER(words_table, context);
    PRINT_OPERATION(words_table, count);
    PRINT_OPERATION(words_table, add);
    PRINT_OPERATION(words_table, raise);
    PRINT_OPERATION(words_table, name_order);
    PRINT_OPERATION(words_table, begins);
    PRINT_OPERATION(words_table, ends);
    PRINT_OPERATION(words_table, letter);
    PRINT_OPERATION(words_table, tell);
    PRINT_OPERATION(words_table, release_count);
    PRINT_OPERATION(words_table, release_refusal);
    PRINT_STRUCT(words_listener);
    PRINT_MEMBER(words_listener, size);
    PRINT_MEMBER(words_listener, context);
    PRINT_OPERATION(words_listener, hear);
    PRINT_OPERATION(words_listener, finish);
}

int main(void) {
    print_answers();
    print_tables();
    return 0;
}
