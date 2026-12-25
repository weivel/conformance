/**
 * `proof_check <library.json> <library>` is given a finished library, calls every operation of its contract through the
 * description it carries, and compares the answers. It stands where a stranger's host does: it uses the standard's
 * public functions alone, has no header of the library, and is not told what language the library was written in. It
 * finds each operation, parameter, struct and member by name in the description.
 */
#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#else
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#include "weivel/calls.h"
#include "weivel/closures.h"
#include "weivel/contracts.h"
#include "weivel/library.h"

#define CONTRACT "example.words"
#define MOST_PARAMETERS 16
#define NO_OPERATION ((size_t)-1)
#define ROOM_BYTES 256
#define GUARD 0xA5

typedef void (*any_function)(void);
typedef const char *(*text_function)(void);
typedef const void *(*table_function)(void);
typedef const weivel_standard_description description_t;
typedef const weivel_standard_described_type type_t;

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
    unsigned char called[64];
} bound;

/** Room for any struct of the contract, laid out by its description alone. */
typedef union room {
    unsigned char bytes[ROOM_BYTES];
    double real;
    uint64_t wide;
    void *pointer;
} room;

/** What is wrong with the library or this program's own idea of the contract, after which nothing can be called. */
static void give_up(const char *what, const char *name) {
    fprintf(stderr, "refused: %s `%s`\n", what, name);
    exit(1);
}

/* Structs by name. */

static type_t *type_of(description_t *description, const char *name) {
    size_t at;
    for (at = 0; at < description->type_count; at++) {
        if (strcmp(description->types[at].name, name) == 0) {
            return &description->types[at];
        }
    }
    give_up("the contract holds no struct", name);
    return NULL;
}

/** Where a member lies in the struct at `base`. */
static void *member(description_t *description, const char *type, void *base, const char *name, uint32_t kind) {
    type_t *found = type_of(description, type);
    size_t at;
    for (at = 0; at < found->member_count; at++) {
        if (strcmp(found->members[at].name, name) == 0 && found->members[at].kind == kind) {
            return (unsigned char *)base + found->members[at].offset;
        }
    }
    give_up("the contract holds no such member of that kind", name);
    return NULL;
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
#define TEXT_IN(words, type, base, name) MEMBER(words, const char *, text, type, base, name)

/** An empty answer of a caller that knows `size` bytes of the struct, and guard bytes behind it. */
static room empty_of(const bound *words, const char *type, size_t size) {
    room answer;
    memset(&answer, GUARD, sizeof answer);
    if (size > sizeof answer / 2) {
        give_up("this program has no room for the struct", type);
    }
    memset(&answer, 0, size);
    MEMBER(words, uint32_t, u32, type, &answer, "size") = (uint32_t)size;
    return answer;
}

static room empty(const bound *words, const char *type) {
    return empty_of(words, type, type_of(words->description, type)->size);
}

/** Whether nothing was written behind the `size` bytes the caller owns, and its `size` still says so. */
static int is_kept_within(const bound *words, const char *type, room *answer, size_t size) {
    size_t at;
    for (at = size; at < sizeof answer->bytes; at++) {
        if (answer->bytes[at] != GUARD) {
            return 0;
        }
    }
    return MEMBER(words, uint32_t, u32, type, answer, "size") == size;
}

/** Whether every member the caller has of a released answer, but its `size`, is empty again. */
static int is_emptied(const bound *words, const char *type, const room *answer, size_t size) {
    static const unsigned char NOTHING[ROOM_BYTES] = {0};
    type_t *found = type_of(words->description, type);
    size_t at;
    for (at = 1; at < found->member_count; at++) {
        const weivel_standard_described_member *held = &found->members[at];
        if (held->offset + held->size <= size && memcmp(answer->bytes + held->offset, NOTHING, held->size) != 0) {
            return 0;
        }
    }
    return 1;
}

/* Calls by name. */

static size_t operation_of(description_t *description, const char *name) {
    size_t at;
    for (at = 0; at < description->operation_count; at++) {
        if (strcmp(description->operations[at].name, name) == 0) {
            return at;
        }
    }
    give_up("the contract holds no operation", name);
    return NO_OPERATION;
}

/** The place of a parameter among those after the context. */
static size_t place_of(const weivel_standard_described_operation *operation, const char *name) {
    size_t at;
    for (at = 1; at < operation->parameter_count && at <= MOST_PARAMETERS; at++) {
        if (strcmp(operation->parameters[at].name, name) == 0) {
            return at - 1;
        }
    }
    give_up("an operation holds no parameter", name);
    return 0;
}

/**
 * Calls an operation with pairs of a parameter's name and a pointer to its argument, NULL after the last. An argument
 * goes where the text puts its name, so a text naming two in each other's place hands them in wrongly, as it would for
 * any caller that trusts it.
 */
static weivel_status call(bound *words, const char *name, ...) {
    size_t index = operation_of(words->description, name);
    const weivel_standard_described_operation *operation = &words->description->operations[index];
    void *arguments[MOST_PARAMETERS] = {NULL};
    weivel_status answered = WEIVEL_STATUS_MALFORMED;
    const char *parameter;
    va_list given;
    va_start(given, name);
    while ((parameter = va_arg(given, const char *)) != NULL) {
        arguments[place_of(operation, parameter)] = va_arg(given, void *);
    }
    va_end(given);
    CHECK(weivel_standard_calls_invoke(words->calls, words->table, index, arguments, &answered) == WEIVEL_STATUS_OK);
    words->called[index % sizeof words->called] = 1;
    return answered;
}

static int says(const char *text, const char *expected) {
    return text != NULL && strcmp(text, expected) == 0;
}

/* The operations. */

/** A refusal says what is wrong and what to do, and its release leaves it empty. */
static void refuses_with(bound *words, weivel_status status, room *refusal, const char *detail, const char *fix) {
    size_t size = type_of(words->description, "words_refusal")->size;
    void *place = refusal;
    CHECK(status == WEIVEL_STATUS_REFUSED);
    CHECK(says(TEXT_IN(words, "words_refusal", refusal, "detail"), detail));
    CHECK(says(TEXT_IN(words, "words_refusal", refusal, "fix"), fix));
    CHECK(call(words, "release_refusal", "refusal", &place, NULL) == WEIVEL_STATUS_OK);
    CHECK(is_emptied(words, "words_refusal", refusal, size) && is_kept_within(words, "words_refusal", refusal, size));
}

static weivel_status count(bound *words, const char *text, room *into, room *refusal) {
    void *answer = into;
    void *refused = refusal;
    return call(words, "count", "text", &text, "answer", &answer, "refusal", &refused, NULL);
}

static void release_count(bound *words, room *answer) {
    void *place = answer;
    CHECK(call(words, "release_count", "answer", &place, NULL) == WEIVEL_STATUS_OK);
}

static void holds_the_count(bound *words, room *answer) {
    static const uint32_t LENGTHS[] = {2, 4, 5, 3};
    const uint32_t *lengths = MEMBER(words, const uint32_t *, array, "words_count", answer, "lengths");
    CHECK(MEMBER(words, uint64_t, u64, "words_count", answer, "words") == 4);
    CHECK(says(TEXT_IN(words, "words_count", answer, "longest"), "every"));
    CHECK(MEMBER(words, size_t, size, "words_count", answer, "length_count") == 4);
    CHECK(lengths != NULL && memcmp(lengths, LENGTHS, sizeof LENGTHS) == 0);
}

/**
 * A caller of `size` bytes: one built before the struct grew, one of today, or one built after it grew again. The
 * library fills and frees what the caller has, writes nothing behind it, and leaves its `size` alone.
 */
static void counts_for_a_caller_of(bound *words, size_t size) {
    room answer = empty_of(words, "words_count", size);
    CHECK(count(words, "  to call every   one ", &answer, NULL) == WEIVEL_STATUS_OK);
    holds_the_count(words, &answer);
    CHECK(is_kept_within(words, "words_count", &answer, size));
    release_count(words, &answer);
    CHECK(is_emptied(words, "words_count", &answer, size) && is_kept_within(words, "words_count", &answer, size));
    release_count(words, &answer);
    CHECK(is_kept_within(words, "words_count", &answer, size));
}

static void serves_callers_of_every_age(bound *words) {
    type_t *type = type_of(words->description, "words_count");
    room answer = empty(words, "words_count");
    CHECK(type->first_shape < type->size);
    counts_for_a_caller_of(words, type->first_shape);
    counts_for_a_caller_of(words, type->size);
    counts_for_a_caller_of(words, type->size + 16);
    CHECK(count(words, "to call", &answer, NULL) == WEIVEL_STATUS_OK);
    CHECK(says(TEXT_IN(words, "words_count", &answer, "shortest"), "to"));
    release_count(words, &answer);
    answer = empty_of(words, "words_count", type->first_shape - sizeof(void *));
    CHECK(count(words, "to call", &answer, NULL) == WEIVEL_STATUS_MALFORMED);
}

/** Two answers held at once are each their own, and one still held is not filled again. */
static void keeps_each_answer(bound *words) {
    room first = empty(words, "words_count");
    room second = empty(words, "words_count");
    CHECK(count(words, "to call every one", &first, NULL) == WEIVEL_STATUS_OK);
    CHECK(count(words, "another", &second, NULL) == WEIVEL_STATUS_OK);
    holds_the_count(words, &first);
    CHECK(count(words, "again", &first, NULL) == WEIVEL_STATUS_MALFORMED);
    holds_the_count(words, &first);
    release_count(words, &second);
    holds_the_count(words, &first);
    release_count(words, &first);
}

static void refuses_a_text_without_words(bound *words) {
    room answer = empty(words, "words_count");
    room refusal = empty(words, "words_refusal");
    refuses_with(words, count(words, "   ", &answer, &refusal), &refusal, "the text holds no word",
                 "hand in a text with a word");
    CHECK(count(words, "   ", &answer, NULL) == WEIVEL_STATUS_REFUSED);
}

static void stands_nothing_handed_in(bound *words) {
    void *nothing = NULL;
    room answer = empty(words, "words_count");
    CHECK(count(words, NULL, &answer, NULL) == WEIVEL_STATUS_MALFORMED);
    CHECK(count(words, "a word", NULL, NULL) == WEIVEL_STATUS_MALFORMED);
    CHECK(call(words, "release_count", "answer", &nothing, NULL) == WEIVEL_STATUS_OK);
    CHECK(call(words, "release_refusal", "refusal", &nothing, NULL) == WEIVEL_STATUS_OK);
}

static void write_weight(const bound *words, void *weight, uint32_t narrow, uint64_t wide, int64_t negative,
                         double real, size_t place, const char *name) {
    MEMBER(words, uint32_t, u32, "words_weight", weight, "narrow") = narrow;
    MEMBER(words, uint64_t, u64, "words_weight", weight, "wide") = wide;
    MEMBER(words, int64_t, i64, "words_weight", weight, "negative") = negative;
    MEMBER(words, double, f64, "words_weight", weight, "real") = real;
    MEMBER(words, size_t, size, "words_weight", weight, "place") = place;
    TEXT_IN(words, "words_weight", weight, "name") = name;
}

static void adds_weights(bound *words) {
    type_t *type = type_of(words->description, "words_weight");
    room weights;
    room sum;
    void *given = &weights;
    void *answer = &sum;
    size_t weight_count = 3;
    memset(&weights, 0, sizeof weights);
    memset(&sum, 0xff, sizeof sum);
    if (type->size * weight_count > sizeof weights) {
        give_up("this program has no room for three of", "words_weight");
    }
    write_weight(words, weights.bytes, 1, UINT64_C(0x100000000), -5, 0.5, 7, "first");
    write_weight(words, weights.bytes + type->size, 20, UINT64_C(0x200000000), 3, 0.25, 70, "second");
    write_weight(words, weights.bytes + 2 * type->size, 300, 4, INT64_C(-0x100000000), 8, 700, "third");
    CHECK(call(words, "add", "weights", &given, "weight_count", &weight_count, "sum", &answer, NULL) ==
          WEIVEL_STATUS_OK);
    CHECK(MEMBER(words, uint32_t, u32, "words_weight", &sum, "narrow") == 321);
    CHECK(MEMBER(words, uint64_t, u64, "words_weight", &sum, "wide") == UINT64_C(0x300000004));
    CHECK(MEMBER(words, int64_t, i64, "words_weight", &sum, "negative") == INT64_C(-0x100000002));
    CHECK(MEMBER(words, double, f64, "words_weight", &sum, "real") == 8.75);
    CHECK(MEMBER(words, size_t, size, "words_weight", &sum, "place") == 777);
    CHECK(says(TEXT_IN(words, "words_weight", &sum, "name"), "third"));
}

static void raises_each_number(bound *words) {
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
    CHECK(call(words, "raise", "narrow", &narrow, "wide", &wide, "negative", &negative, "real", &real, "place", &place,
               "narrow_raised", &answers[0], "wide_raised", &answers[1], "negative_raised", &answers[2], "real_raised",
               &answers[3], "place_raised", &answers[4], NULL) == WEIVEL_STATUS_OK);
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
    give_up("the contract holds no order", name);
    return 0;
}

static void names_an_order(bound *words) {
    uint32_t order = order_named(words->description, "WORDS_DESCENDING");
    const char *name = NULL;
    void *answer = &name;
    CHECK(call(words, "name_order", "order", &order, "name", &answer, NULL) == WEIVEL_STATUS_OK &&
          says(name, "descending"));
    order = order_named(words->description, "WORDS_ASCENDING");
    CHECK(call(words, "name_order", "order", &order, "name", &answer, NULL) == WEIVEL_STATUS_OK &&
          says(name, "ascending"));
    order = 9;
    CHECK(call(words, "name_order", "order", &order, "name", &answer, NULL) == WEIVEL_STATUS_NONE);
}

static uint32_t compares(bound *words, const char *operation, const char *text, const char *part) {
    uint32_t answered = 9;
    void *answer = &answered;
    CHECK(call(words, operation, "text", &text, "part", &part, "answer", &answer, NULL) == WEIVEL_STATUS_OK);
    return answered;
}

/** Two operations of the same kinds, each taking two texts, which nothing but the answers tells apart. */
static void tells_the_beginning_from_the_end(bound *words) {
    CHECK(compares(words, "begins", "one two", "one") == 1);
    CHECK(compares(words, "begins", "one two", "two") == 0);
    CHECK(compares(words, "ends", "one two", "one") == 0);
    CHECK(compares(words, "ends", "one two", "two") == 1);
}

static void reads_a_letter(bound *words) {
    const char *text = "abc";
    uint64_t at = 2;
    uint32_t answered = 0;
    void *answer = &answered;
    room refusal = empty(words, "words_refusal");
    void *refused = &refusal;
    CHECK(call(words, "letter", "text", &text, "at", &at, "letter", &answer, "refusal", &refused, NULL) ==
              WEIVEL_STATUS_OK &&
          answered == 'c');
    at = 3;
    refuses_with(words, call(words, "letter", "text", &text, "at", &at, "letter", &answer, "refusal", &refused, NULL),
                 &refusal, "the text ends before that place", "ask for a place inside the text");
}

/* The table handed in. */

/** What the listener heard, and from which word on it wants no more. */
typedef struct heard {
    description_t *description;
    char words[64];
    uint64_t next;
    uint64_t stops_at;
    uint64_t finished_after;
} heard;

#define NOT_FINISHED UINT64_MAX

static weivel_status hear(heard *into, const char *word, uint64_t at) {
    size_t used = strlen(into->words);
    CHECK(at == into->next);
    if (at == into->stops_at) {
        return WEIVEL_STATUS_NONE;
    }
    into->next++;
    snprintf(into->words + used, sizeof into->words - used, "%s.", word);
    return WEIVEL_STATUS_OK;
}

static weivel_status listen(void *context, size_t index, void **arguments) {
    heard *into = context;
    const weivel_standard_described_operation *operation = &into->description->operations[index];
    if (strcmp(operation->name, "hear") == 0) {
        return hear(into, *(const char **)arguments[place_of(operation, "word")],
                    *(uint64_t *)arguments[place_of(operation, "at")]);
    }
    into->finished_after = *(uint64_t *)arguments[place_of(operation, "told")];
    return WEIVEL_STATUS_OK;
}

static weivel_status tell(bound *words, const void *listener, heard *into, uint64_t stops_at, uint64_t *told) {
    const char *text = "to be  heard";
    void *answer = told;
    into->words[0] = '\0';
    into->next = 0;
    into->stops_at = stops_at;
    into->finished_after = NOT_FINISHED;
    return call(words, "tell", "text", &text, "listener", &listener, "told", &answer, NULL);
}

/** A listener built before `finish` was added, its `size` ending there, is served without it. */
static void serves_an_older_listener(bound *words, const void *listener, heard *into) {
    type_t *type = type_of(into->description, "words_listener");
    room older;
    uint64_t told = 9;
    memset(&older, GUARD, sizeof older);
    memcpy(&older, listener, type->first_shape);
    *(uint32_t *)member(into->description, "words_listener", &older, "size", KIND_u32) = (uint32_t)type->first_shape;
    CHECK(tell(words, &older, into, 9, &told) == WEIVEL_STATUS_OK);
    CHECK(told == 3 && says(into->words, "to.be.heard.") && into->finished_after == NOT_FINISHED);
}

static void calls_a_table_handed_in(bound *words) {
    heard into = {NULL, "", 0, 0, 0};
    uint64_t told = 9;
    weivel_standard_closures *made = NULL;
    const void *listener = NULL;
    if (words->description->definition_count != 1) {
        give_up("the contract nests no", "words_listener");
    }
    into.description = words->description->definitions[0];
    if (weivel_standard_closures_make(into.description, listen, &into, NULL, &made, &listener) != WEIVEL_STATUS_OK) {
        give_up("no table could be made of", "words_listener");
    }
    CHECK(tell(words, listener, &into, 9, &told) == WEIVEL_STATUS_OK);
    CHECK(told == 3 && says(into.words, "to.be.heard.") && into.finished_after == 3);
    CHECK(tell(words, listener, &into, 1, &told) == WEIVEL_STATUS_NONE);
    CHECK(told == 1 && says(into.words, "to.") && into.finished_after == NOT_FINISHED);
    serves_an_older_listener(words, listener, &into);
    weivel_standard_closures_release(made);
}

static void every_operation_was_called(const bound *words) {
    size_t at;
    for (at = 0; at < words->description->operation_count; at++) {
        if (!words->called[at % sizeof words->called]) {
            fprintf(stderr, "`%s` was never called\n", words->description->operations[at].name);
            failures++;
        }
    }
}

static void check_answers(bound *words) {
    serves_callers_of_every_age(words);
    keeps_each_answer(words);
    refuses_a_text_without_words(words);
    stands_nothing_handed_in(words);
    adds_weights(words);
    raises_each_number(words);
    names_an_order(words);
    tells_the_beginning_from_the_end(words);
    reads_a_letter(words);
    calls_a_table_handed_in(words);
    every_operation_was_called(words);
}

/* The library, opened as a host opens one. */

static void *open_library(const char *path) {
#if defined(_WIN32)
    return (void *)LoadLibraryA(path);
#else
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
}

static any_function function_named(void *module, const char *name) {
    any_function function = NULL;
#if defined(_WIN32)
    function = (any_function)GetProcAddress((HMODULE)module, name);
#else
    void *found = dlsym(module, name);
    memcpy(&function, &found, sizeof function);
#endif
    if (function == NULL) {
        give_up("the library exports no", name);
    }
    return function;
}

static char *read_file(const char *path, size_t *length) {
    static char bytes[1 << 16];
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        give_up("there is no", path);
    }
    *length = fread(bytes, 1, sizeof bytes, file);
    fclose(file);
    return bytes;
}

static void tell_refusal(const weivel_standard_refusal *refusal) {
    fprintf(stderr, "%s; %s\n", refusal->detail == NULL ? "" : refusal->detail,
            refusal->fix == NULL ? "" : refusal->fix);
}

static void read_declaration(const char *path, weivel_standard_library *declaration) {
    weivel_standard_refusal refusal = WEIVEL_INIT(weivel_standard_refusal);
    size_t length = 0;
    const char *json = read_file(path, &length);
    if (weivel_standard_read_library(json, length, declaration, &refusal) != WEIVEL_STATUS_OK ||
        declaration->described_by == NULL) {
        tell_refusal(&refusal);
        give_up("no text is declared by", path);
    }
}

static weivel_standard_contracts *read_text(void *module, const char *described_by) {
    weivel_standard_refusal refusal = WEIVEL_INIT(weivel_standard_refusal);
    weivel_standard_contracts *contracts = NULL;
    const char *text = ((text_function)function_named(module, described_by))();
    if (text == NULL ||
        weivel_standard_read_contracts(text, strlen(text), &contracts, &refusal) != WEIVEL_STATUS_OK) {
        tell_refusal(&refusal);
        give_up("no text can be read from", described_by);
    }
    return contracts;
}

/** The library offers the contract where its declaration lists it, at the same revision. */
static void is_declared(const weivel_standard_library *declaration, const weivel_standard_contract *contract) {
    size_t at;
    for (at = 0; at < declaration->service_count; at++) {
        if (strcmp(declaration->services[at].id, contract->id) == 0 &&
            declaration->services[at].revision == contract->revision) {
            return;
        }
    }
    give_up("the declaration lists no service, or another revision of it,", contract->id);
}

/** A table of another size than its text says was built from another text, and calling through it would crash. */
static void bind(void *module, const weivel_standard_contract *contract, bound *words) {
    uint32_t size = 0;
    if (contract == NULL || contract->table != WEIVEL_STANDARD_CONTRACT_ANSWERED) {
        give_up("the library answers no table of", CONTRACT);
    }
    words->description = contract->description;
    words->table = ((table_function)function_named(module, contract->answered_by))();
    if (words->table == NULL) {
        give_up("no table is answered by", contract->answered_by);
    }
    memcpy(&size, words->table, sizeof size);
    if (size != type_of(words->description, words->description->definition)->size) {
        give_up("the table has another size than the text says of", contract->id);
    }
    if (weivel_standard_calls_make(words->description, NULL, &words->calls) != WEIVEL_STATUS_OK) {
        give_up("no calls can be prepared for", contract->id);
    }
}

int main(int argument_count, char **arguments) {
    weivel_standard_library declaration = WEIVEL_INIT(weivel_standard_library);
    weivel_standard_contracts *contracts;
    const weivel_standard_contract *contract;
    bound words = {NULL, NULL, NULL, {0}};
    void *module;
    if (argument_count != 3) {
        fprintf(stderr, "usage: proof_check <library.json> <library>\n");
        return 2;
    }
    read_declaration(arguments[1], &declaration);
    module = open_library(arguments[2]);
    if (module == NULL) {
        give_up("the library cannot be loaded,", arguments[2]);
    }
    contracts = read_text(module, declaration.described_by);
    contract = weivel_standard_contract_named(contracts, CONTRACT);
    bind(module, contract, &words);
    is_declared(&declaration, contract);
    check_answers(&words);
    weivel_standard_calls_release(words.calls);
    weivel_standard_contracts_release(contracts);
    weivel_standard_library_release(&declaration);
    if (failures == 0) {
        printf("every operation of `%s` answers as its contract says\n", CONTRACT);
    }
    return failures == 0 ? 0 : 1;
}
