/**
 * `proof_check <library.json> <library>` stands where a stranger's host does: with the standard's public functions alone
 * it opens a finished library, reads the text it carries, binds the table and calls it. It has no header of the library
 * and is not told what language it was written in. What every operation answers is `weivel-library call`'s to compare
 * (words.calls); here is what that cannot show, since it holds one answer at a time: two held at once.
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
#include "weivel/contracts.h"
#include "weivel/library.h"

#define CONTRACT "example.words"
#define MOST_PARAMETERS 16
#define ROOM_BYTES 256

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
} bound;

/**
 * Room for any struct of the contract, laid out by its description alone. It names every type MEMBER goes through, since
 * a compiler may lose a write through a type the union does not hold.
 */
typedef union room {
    unsigned char bytes[ROOM_BYTES];
    uint32_t u32;
    uint64_t u64;
    size_t size;
    const char *text;
    const uint32_t *array;
} room;

/** What is wrong with the library or this program's own idea of the contract, after which nothing can be called. */
static _Noreturn void give_up(const char *what, const char *name) {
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
}

#define KIND_u32 WEIVEL_STANDARD_DESCRIBED_U32
#define KIND_u64 WEIVEL_STANDARD_DESCRIBED_U64
#define KIND_size WEIVEL_STANDARD_DESCRIBED_SIZE
#define KIND_text WEIVEL_STANDARD_DESCRIBED_TEXT
#define KIND_array WEIVEL_STANDARD_DESCRIBED_ARRAY
#define MEMBER(words, ctype, kind, type, base, name)                                                                  \
    (*(ctype *)member((words)->description, type, base, name, KIND_##kind))
#define TEXT_IN(words, type, base, name) MEMBER(words, const char *, text, type, base, name)

static room empty(const bound *words, const char *type) {
    room answer;
    size_t size = type_of(words->description, type)->size;
    if (size > sizeof answer) {
        give_up("this program has no room for the struct", type);
    }
    memset(&answer, 0, sizeof answer);
    MEMBER(words, uint32_t, u32, type, &answer, "size") = (uint32_t)size;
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
    give_up("the contract holds no operation", name);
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
    return answered;
}

static int says(const char *text, const char *expected) {
    return text != NULL && strcmp(text, expected) == 0;
}

/* The operations. */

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

/** One call whose arguments and answer tell it from any other, so binding is proven and not opening alone. */
static void calls_one_operation(bound *words) {
    const char *text = "one two";
    const char *part = "one";
    uint32_t begins = 9;
    void *answer = &begins;
    CHECK(call(words, "begins", "text", &text, "part", &part, "answer", &answer, NULL) == WEIVEL_STATUS_OK);
    CHECK(begins == 1);
}

static void check_answers(bound *words) {
    calls_one_operation(words);
    keeps_each_answer(words);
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
    bound words = {NULL, NULL, NULL};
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
        printf("`%s` is bound and called\n", CONTRACT);
    }
    return failures == 0 ? 0 : 1;
}
