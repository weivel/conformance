/**
 * `proof_check <folder>` is given a finished library with its `library.json`, calls every operation of its contract
 * through the description it carries, and compares the answers. It has no header of the library and is not told what
 * language the library was written in: it finds each operation, struct and member by name in the description.
 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "allocation.h"
#include "beside.h"
#include "carried.h"
#include "loaded.h"

#include "weivel/calls.h"
#include "weivel/closures.h"

#define CONTRACT "example.words"
#define MOST_PARAMETERS 16
#define NO_OPERATION ((size_t)-1)

typedef const void *(*table_function)(void);
typedef const weivel_standard_description description_t;

static int failures;

#define CHECK(condition)                                                                                              \
    do {                                                                                                              \
        if (!(condition)) {                                                                                           \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #condition);                             \
            failures++;                                                                                               \
        }                                                                                                             \
    } while (0)

/** The bound contract: what every call goes through. */
typedef struct bound {
    description_t *description;
    const void *table;
    weivel_standard_calls *calls;
    unsigned char *called;
} bound;

/** Room for any struct of the contract, laid out by its description alone. */
typedef union room {
    unsigned char bytes[256];
    double real;
    uint64_t wide;
    void *pointer;
} room;

/* Structs by name. */

static const weivel_standard_described_type *type_of(description_t *description, const char *name) {
    size_t at;
    for (at = 0; at < description->type_count; at++) {
        if (strcmp(description->types[at].name, name) == 0) {
            return &description->types[at];
        }
    }
    fprintf(stderr, "the contract holds no struct `%s`\n", name);
    failures++;
    return NULL;
}

/** Where a member lies in the struct at `base`; the program ends when the description holds none of the kind. */
static void *member(description_t *description, const char *type, void *base, const char *name, uint32_t kind) {
    const weivel_standard_described_type *found = type_of(description, type);
    size_t at;
    for (at = 0; found != NULL && at < found->member_count; at++) {
        if (strcmp(found->members[at].name, name) == 0 && found->members[at].kind == kind) {
            return (unsigned char *)base + found->members[at].offset;
        }
    }
    fprintf(stderr, "the struct `%s` holds no `%s` of kind %u\n", type, name, (unsigned)kind);
    exit(1);
}

#define KIND_u32 WEIVEL_STANDARD_DESCRIBED_U32
#define KIND_u64 WEIVEL_STANDARD_DESCRIBED_U64
#define KIND_i64 WEIVEL_STANDARD_DESCRIBED_I64
#define KIND_f64 WEIVEL_STANDARD_DESCRIBED_F64
#define KIND_size WEIVEL_STANDARD_DESCRIBED_SIZE
#define KIND_text WEIVEL_STANDARD_DESCRIBED_TEXT
#define KIND_array WEIVEL_STANDARD_DESCRIBED_ARRAY
#define MEMBER(words, ctype, kind, type, base, name)                                                                  \
    (*(ctype *)member((words)->description, type, base, name, KIND_##kind))

/** An empty answer: zeroed, its `size` that of the struct. */
static room empty(const bound *words, const char *type) {
    const weivel_standard_described_type *found = type_of(words->description, type);
    room answer;
    memset(&answer, 0, sizeof answer);
    if (found != NULL && found->size <= sizeof answer) {
        MEMBER(words, uint32_t, u32, type, &answer, "size") = (uint32_t)found->size;
    } else {
        CHECK(found == NULL);
    }
    return answer;
}

/* Calls by name. */

static size_t operation_of(description_t *description, const char *name) {
    size_t at;
    for (at = 0; at < description->operation_count; at++) {
        if (strcmp(description->operations[at].name, name) == 0) {
            return at;
        }
    }
    return NO_OPERATION;
}

/** Calls an operation with a pointer to each argument after the context, `count` of them. */
static weivel_status call(const bound *words, const char *name, size_t count, ...) {
    size_t operation = operation_of(words->description, name);
    void *arguments[MOST_PARAMETERS];
    weivel_status answered = WEIVEL_STATUS_MALFORMED;
    va_list given;
    size_t at;
    if (operation == NO_OPERATION || words->description->operations[operation].parameter_count != count + 1) {
        fprintf(stderr, "the contract holds no operation `%s` of %u arguments\n", name, (unsigned)count);
        failures++;
        return WEIVEL_STATUS_MALFORMED;
    }
    va_start(given, count);
    for (at = 0; at < count; at++) {
        arguments[at] = va_arg(given, void *);
    }
    va_end(given);
    CHECK(weivel_standard_calls_invoke(words->calls, words->table, operation, arguments, &answered) ==
          WEIVEL_STATUS_OK);
    words->called[operation] = 1;
    return answered;
}

static int says(const char *text, const char *expected) {
    return text != NULL && strcmp(text, expected) == 0;
}

/* The operations. */

/** A refusal says what is wrong and what to do, and its release leaves it empty. */
static void refuses_with(const bound *words, weivel_status status, room *refusal, const char *detail,
                         const char *fix) {
    void *place = refusal;
    CHECK(status == WEIVEL_STATUS_REFUSED);
    CHECK(says(MEMBER(words, const char *, text, "words_refusal", refusal, "detail"), detail));
    CHECK(says(MEMBER(words, const char *, text, "words_refusal", refusal, "fix"), fix));
    CHECK(call(words, "release_refusal", 1, &place) == WEIVEL_STATUS_OK);
    CHECK(MEMBER(words, const char *, text, "words_refusal", refusal, "detail") == NULL);
}

static void counts_words(const bound *words) {
    static const uint32_t LENGTHS[] = {2, 4, 5, 3};
    const char *text = "  to call every   one ";
    room count = empty(words, "words_count");
    room refusal = empty(words, "words_refusal");
    void *answer = &count;
    void *refused = &refusal;
    const uint32_t *lengths;
    CHECK(call(words, "count", 3, &text, &answer, &refused) == WEIVEL_STATUS_OK);
    CHECK(MEMBER(words, uint64_t, u64, "words_count", &count, "words") == 4);
    CHECK(says(MEMBER(words, const char *, text, "words_count", &count, "longest"), "every"));
    CHECK(MEMBER(words, size_t, size, "words_count", &count, "length_count") == 4);
    lengths = MEMBER(words, const uint32_t *, array, "words_count", &count, "lengths");
    CHECK(lengths != NULL && memcmp(lengths, LENGTHS, sizeof LENGTHS) == 0);
    CHECK(call(words, "release_count", 1, &answer) == WEIVEL_STATUS_OK);
    CHECK(MEMBER(words, const char *, text, "words_count", &count, "longest") == NULL);
    text = "   ";
    refuses_with(words, call(words, "count", 3, &text, &answer, &refused), &refusal, "the text holds no word",
                 "hand in a text with a word");
    refused = NULL;
    CHECK(call(words, "count", 3, &text, &answer, &refused) == WEIVEL_STATUS_REFUSED);
}

static void write_weight(const bound *words, void *weight, uint32_t narrow, uint64_t wide, int64_t negative,
                         double real, size_t place, const char *name) {
    MEMBER(words, uint32_t, u32, "words_weight", weight, "narrow") = narrow;
    MEMBER(words, uint64_t, u64, "words_weight", weight, "wide") = wide;
    MEMBER(words, int64_t, i64, "words_weight", weight, "negative") = negative;
    MEMBER(words, double, f64, "words_weight", weight, "real") = real;
    MEMBER(words, size_t, size, "words_weight", weight, "place") = place;
    MEMBER(words, const char *, text, "words_weight", weight, "name") = name;
}

static void adds_weights(const bound *words) {
    const weivel_standard_described_type *type = type_of(words->description, "words_weight");
    room weights;
    room sum;
    void *given = &weights;
    void *answer = &sum;
    size_t count = 3;
    memset(&weights, 0, sizeof weights);
    memset(&sum, 0xff, sizeof sum);
    if (type == NULL || type->size * count > sizeof weights) {
        CHECK(!"three weights have room");
        return;
    }
    write_weight(words, weights.bytes, 1, UINT64_C(0x100000000), -5, 0.5, 7, "first");
    write_weight(words, weights.bytes + type->size, 20, UINT64_C(0x200000000), 3, 0.25, 70, "second");
    write_weight(words, weights.bytes + 2 * type->size, 300, 4, INT64_C(-0x100000000), 8, 700, "third");
    CHECK(call(words, "add", 3, &given, &count, &answer) == WEIVEL_STATUS_OK);
    CHECK(MEMBER(words, uint32_t, u32, "words_weight", &sum, "narrow") == 321);
    CHECK(MEMBER(words, uint64_t, u64, "words_weight", &sum, "wide") == UINT64_C(0x300000004));
    CHECK(MEMBER(words, int64_t, i64, "words_weight", &sum, "negative") == INT64_C(-0x100000002));
    CHECK(MEMBER(words, double, f64, "words_weight", &sum, "real") == 8.75);
    CHECK(MEMBER(words, size_t, size, "words_weight", &sum, "place") == 777);
    CHECK(says(MEMBER(words, const char *, text, "words_weight", &sum, "name"), "third"));
}

static void raises_each_number(const bound *words) {
    uint32_t narrow = 7;
    uint64_t wide = UINT64_C(0xfffffffff);
    int64_t negative = INT64_C(-0x100000000);
    double real = 0.5;
    size_t place = 41;
    uint32_t narrow_raised = 0;
    uint64_t wide_raised = 0;
    int64_t negative_raised = 0;
    double real_raised = 0;
    size_t place_raised = 0;
    void *answers[] = {&narrow_raised, &wide_raised, &negative_raised, &real_raised, &place_raised};
    CHECK(call(words, "raise", 10, &narrow, &wide, &negative, &real, &place, &answers[0], &answers[1], &answers[2],
               &answers[3], &answers[4]) == WEIVEL_STATUS_OK);
    CHECK(narrow_raised == 8 && wide_raised == UINT64_C(0x1000000000) && negative_raised == INT64_C(-0xffffffff));
    CHECK(real_raised == 1.5 && place_raised == 42);
}

static uint32_t order_named(description_t *description, const char *name) {
    size_t at;
    for (at = 0; description->enum_count == 1 && at < description->enums[0].entry_count; at++) {
        if (strcmp(description->enums[0].entries[at].name, name) == 0) {
            return description->enums[0].entries[at].number;
        }
    }
    return 0;
}

static void names_an_order(const bound *words) {
    uint32_t order = order_named(words->description, "WORDS_DESCENDING");
    const char *name = NULL;
    void *answer = &name;
    CHECK(call(words, "name_order", 2, &order, &answer) == WEIVEL_STATUS_OK && says(name, "descending"));
    order = order_named(words->description, "WORDS_ASCENDING");
    CHECK(call(words, "name_order", 2, &order, &answer) == WEIVEL_STATUS_OK && says(name, "ascending"));
    order = 9;
    CHECK(call(words, "name_order", 2, &order, &answer) == WEIVEL_STATUS_NONE);
}

/** Two operations of the same kinds, which nothing but their answers tells apart. */
static void tells_the_beginning_from_the_end(const bound *words) {
    const char *text = "one two";
    const char *part = "one";
    uint32_t answered = 9;
    void *answer = &answered;
    CHECK(call(words, "begins", 3, &text, &part, &answer) == WEIVEL_STATUS_OK && answered == 1);
    CHECK(call(words, "ends", 3, &text, &part, &answer) == WEIVEL_STATUS_OK && answered == 0);
    part = "two";
    CHECK(call(words, "begins", 3, &text, &part, &answer) == WEIVEL_STATUS_OK && answered == 0);
    CHECK(call(words, "ends", 3, &text, &part, &answer) == WEIVEL_STATUS_OK && answered == 1);
}

static void reads_a_letter(const bound *words) {
    const char *text = "abc";
    uint64_t at = 2;
    uint32_t answered = 0;
    void *answer = &answered;
    room refusal = empty(words, "words_refusal");
    void *refused = &refusal;
    CHECK(call(words, "letter", 4, &text, &at, &answer, &refused) == WEIVEL_STATUS_OK && answered == 'c');
    at = 3;
    refuses_with(words, call(words, "letter", 4, &text, &at, &answer, &refused), &refusal,
                 "the text ends before that place", "ask for a place inside the text");
}

/** What the table handed in heard, and the status it answers from a place on. */
typedef struct heard {
    char words[64];
    uint64_t next;
    uint64_t stops_at;
} heard;

static weivel_status hear(void *context, size_t operation, void **arguments) {
    heard *into = context;
    const char *word = *(const char **)arguments[0];
    uint64_t at = *(uint64_t *)arguments[1];
    CHECK(operation == 0 && at == into->next);
    if (at == into->stops_at) {
        return WEIVEL_STATUS_NONE;
    }
    into->next++;
    snprintf(into->words + strlen(into->words), sizeof into->words - strlen(into->words), "%s.", word);
    return WEIVEL_STATUS_OK;
}

static void calls_a_table_handed_in(const bound *words) {
    heard into = {"", 0, 9};
    const char *text = "to be  heard";
    uint64_t told = 9;
    void *answer = &told;
    weivel_standard_closures *made = NULL;
    const void *listener = NULL;
    CHECK(words->description->definition_count == 1);
    if (weivel_standard_closures_make(words->description->definitions[0], hear, &into, NULL, &made, &listener) !=
        WEIVEL_STATUS_OK) {
        CHECK(!"the listener was made from its description");
        return;
    }
    CHECK(call(words, "tell", 3, &text, &listener, &answer) == WEIVEL_STATUS_OK);
    CHECK(told == 3 && says(into.words, "to.be.heard."));
    memset(&into, 0, sizeof into);
    into.stops_at = 1;
    CHECK(call(words, "tell", 3, &text, &listener, &answer) == WEIVEL_STATUS_NONE);
    CHECK(told == 1 && says(into.words, "to."));
    weivel_standard_closures_release(made);
}

static void every_operation_was_called(const bound *words) {
    size_t at;
    for (at = 0; at < words->description->operation_count; at++) {
        if (!words->called[at]) {
            fprintf(stderr, "`%s` was never called\n", words->description->operations[at].name);
            failures++;
        }
    }
}

static void check_answers(const bound *words) {
    counts_words(words);
    adds_weights(words);
    raises_each_number(words);
    names_an_order(words);
    tells_the_beginning_from_the_end(words);
    reads_a_letter(words);
    calls_a_table_handed_in(words);
    every_operation_was_called(words);
}

/* The library. */

static int bind(const carried_library *library, bound *words) {
    const weivel_standard_contract *contract = weivel_standard_contract_named(library->contracts, CONTRACT);
    table_function answer;
    if (contract == NULL || contract->table != WEIVEL_STANDARD_CONTRACT_ANSWERED) {
        fprintf(stderr, "the library answers no table of `%s`\n", CONTRACT);
        return 0;
    }
    answer = (table_function)loaded_symbol(library->module, contract->answered_by);
    words->description = contract->description;
    words->table = answer == NULL ? NULL : answer();
    words->called = weivel_standard_memory_allocate_zeroed(contract->description->operation_count, 1);
    if (words->table == NULL || words->called == NULL ||
        weivel_standard_calls_make(contract->description, NULL, &words->calls) != WEIVEL_STATUS_OK) {
        fprintf(stderr, "the table of `%s` cannot be called\n", CONTRACT);
        return 0;
    }
    return 1;
}

static int check_library(const char *declaration, written_text *why) {
    char *path = library_beside(declaration, why);
    carried_library library;
    bound words = {NULL, NULL, NULL, NULL};
    int is_bound = 0;
    if (path == NULL) {
        return 0;
    }
    if (carried_open(declaration, path, &library, why) && library.contracts != NULL) {
        is_bound = bind(&library, &words);
        if (is_bound) {
            check_answers(&words);
        }
    }
    weivel_standard_calls_release(words.calls);
    weivel_standard_memory_release(words.called);
    carried_close(&library);
    weivel_standard_memory_release(path);
    return is_bound;
}

int main(int argument_count, char **arguments) {
    written_text declaration = {NULL, 0, 0, 0};
    written_text why = {NULL, 0, 0, 0};
    int is_checked;
    if (argument_count != 2) {
        fprintf(stderr, "usage: proof_check <folder>\n");
        return 2;
    }
    written_put(&declaration, "%s/library.json", arguments[1]);
    is_checked = !declaration.failed && check_library(declaration.bytes, &why);
    if (why.bytes != NULL) {
        fprintf(stderr, "%s\n", why.bytes);
    }
    written_release(&declaration);
    written_release(&why);
    if (is_checked && failures == 0) {
        printf("every operation of `%s` answers as its contract says\n", CONTRACT);
    }
    return is_checked && failures == 0 ? 0 : 1;
}
