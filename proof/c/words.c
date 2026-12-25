#include "words.h"

#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WORDS_API __declspec(dllexport)
#else
#define WORDS_API __attribute__((visibility("default")))
#endif

/** The bytes of words.contracts and a NUL, written by the build. */
extern const char words_text[];

WORDS_API const char *words_contracts(void);
WORDS_API const void *words_table_of(void);

/* The caller's structs, which may be shorter or longer than ours: their `size` says how much of them there is. */

/** The size of a struct that ends with `last`, the last member or function of its first shape. */
#define FIRST_SHAPE(type, last) (offsetof(type, last) + sizeof(((type *)0)->last))

static size_t size_of(const void *callers) {
    uint32_t size;
    memcpy(&size, callers, sizeof size);
    return size;
}

/** The caller's struct as ours, everything the caller does not have being zero. */
static void read_sized(void *own, size_t own_size, const void *callers) {
    size_t held = size_of(callers);
    memset(own, 0, own_size);
    memcpy(own, callers, held < own_size ? held : own_size);
}

/** Fills what the caller has of the struct, but its `size`, and zeroes what the caller has beyond ours. */
static void write_sized(void *callers, const void *own, size_t own_size) {
    size_t held = size_of(callers);
    size_t shared = held < own_size ? held : own_size;
    memcpy((char *)callers + sizeof(uint32_t), (const char *)own + sizeof(uint32_t), shared - sizeof(uint32_t));
    memset((char *)callers + shared, 0, held - shared);
}

/** Refuses with a reason; a refusal below its first shape, or still holding one, is a malformed call. */
static weivel_status refuse(words_refusal *refusal, const char *detail, const char *fix) {
    words_refusal own;
    if (refusal == NULL) {
        return WEIVEL_STATUS_REFUSED;
    }
    if (size_of(refusal) < FIRST_SHAPE(words_refusal, storage)) {
        return WEIVEL_STATUS_MALFORMED;
    }
    read_sized(&own, sizeof own, refusal);
    if (own.detail != NULL) {
        return WEIVEL_STATUS_MALFORMED;
    }
    own.detail = detail;
    own.fix = fix;
    write_sized(refusal, &own, sizeof own);
    return WEIVEL_STATUS_REFUSED;
}

/* Words. */

/** The next word at or after `*at`, its length into `*length`; NULL past the last. */
static const char *next_word(const char **at, size_t *length) {
    const char *word = *at + strspn(*at, " ");
    *length = strcspn(word, " ");
    *at = word + *length;
    return *length == 0 ? NULL : word;
}

static size_t count_words(const char *text) {
    size_t count = 0;
    size_t length;
    while (next_word(&text, &length) != NULL) {
        count++;
    }
    return count;
}

/** A word of the text and how long it is. */
typedef struct found_word {
    const char *word;
    size_t length;
} found_word;

/** Fills the lengths, for each of which there is room, and finds the first of the longest and of the shortest words. */
static void measure(const char *text, uint32_t *lengths, found_word *longest, found_word *shortest) {
    found_word found;
    size_t at = 0;
    longest->length = 0;
    shortest->length = SIZE_MAX;
    while ((found.word = next_word(&text, &found.length)) != NULL) {
        lengths[at++] = (uint32_t)found.length;
        *longest = found.length > longest->length ? found : *longest;
        *shortest = found.length < shortest->length ? found : *shortest;
    }
}

static char *copy_word(char *into, const found_word *found) {
    memcpy(into, found->word, found->length);
    into[found->length] = '\0';
    return into;
}

/** One block holds all an answer points at, so its release frees one. */
static weivel_status count_into(const char *text, size_t words, words_count *own) {
    size_t copied = strlen(text) + 1;
    uint32_t *lengths = malloc(words * sizeof *lengths + 2 * copied);
    char *texts = (char *)(lengths + words);
    found_word longest;
    found_word shortest;
    if (lengths == NULL) {
        return WEIVEL_STATUS_OUT_OF_MEMORY;
    }
    measure(text, lengths, &longest, &shortest);
    own->words = words;
    own->longest = copy_word(texts, &longest);
    own->lengths = lengths;
    own->length_count = words;
    own->storage = lengths;
    own->shortest = copy_word(texts + copied, &shortest);
    return WEIVEL_STATUS_OK;
}

/* The operations. */

static weivel_status count(void *context, const char *text, words_count *answer, words_refusal *refusal) {
    words_count own;
    size_t words;
    weivel_status status;
    (void)context;
    if (text == NULL || answer == NULL || size_of(answer) < FIRST_SHAPE(words_count, storage)) {
        return WEIVEL_STATUS_MALFORMED;
    }
    read_sized(&own, sizeof own, answer);
    if (own.storage != NULL) {
        return WEIVEL_STATUS_MALFORMED;
    }
    words = count_words(text);
    if (words == 0) {
        return refuse(refusal, "the text holds no word", "hand in a text with a word");
    }
    status = count_into(text, words, &own);
    if (status == WEIVEL_STATUS_OK) {
        write_sized(answer, &own, sizeof own);
    }
    return status;
}

/** Wraps past the largest number, which C leaves undefined for a signed one. */
static int64_t add_wrapping(int64_t one, int64_t other) {
    return (int64_t)((uint64_t)one + (uint64_t)other);
}

/** An element of an array has no `size` and never grows, so it is read and written whole. */
static weivel_status add(void *context, const words_weight *weights, size_t weight_count, words_weight *sum) {
    static const words_weight NOTHING = {0, 0, 0, 0, 0, NULL};
    size_t at;
    (void)context;
    if (sum == NULL || (weights == NULL && weight_count > 0)) {
        return WEIVEL_STATUS_MALFORMED;
    }
    *sum = NOTHING;
    for (at = 0; at < weight_count; at++) {
        sum->narrow += weights[at].narrow;
        sum->wide += weights[at].wide;
        sum->negative = add_wrapping(sum->negative, weights[at].negative);
        sum->real += weights[at].real;
        sum->place += weights[at].place;
        sum->name = weights[at].name;
    }
    return WEIVEL_STATUS_OK;
}

static weivel_status raise(void *context, uint32_t narrow, uint64_t wide, int64_t negative, double real, size_t place,
                           uint32_t *narrow_raised, uint64_t *wide_raised, int64_t *negative_raised,
                           double *real_raised, size_t *place_raised) {
    (void)context;
    if (narrow_raised == NULL || wide_raised == NULL || negative_raised == NULL || real_raised == NULL ||
        place_raised == NULL) {
        return WEIVEL_STATUS_MALFORMED;
    }
    *narrow_raised = narrow + 1;
    *wide_raised = wide + 1;
    *negative_raised = add_wrapping(negative, 1);
    *real_raised = real + 1;
    *place_raised = place + 1;
    return WEIVEL_STATUS_OK;
}

static weivel_status name_order(void *context, uint32_t order, const char **name) {
    (void)context;
    if (name == NULL) {
        return WEIVEL_STATUS_MALFORMED;
    }
    switch (order) {
    case WORDS_ASCENDING:
        *name = "ascending";
        return WEIVEL_STATUS_OK;
    case WORDS_DESCENDING:
        *name = "descending";
        return WEIVEL_STATUS_OK;
    default:
        return WEIVEL_STATUS_NONE;
    }
}

static weivel_status begins(void *context, const char *text, const char *part, uint32_t *answer) {
    (void)context;
    if (text == NULL || part == NULL || answer == NULL) {
        return WEIVEL_STATUS_MALFORMED;
    }
    *answer = strncmp(text, part, strlen(part)) == 0;
    return WEIVEL_STATUS_OK;
}

static weivel_status ends(void *context, const char *text, const char *part, uint32_t *answer) {
    size_t length;
    size_t wanted;
    (void)context;
    if (text == NULL || part == NULL || answer == NULL) {
        return WEIVEL_STATUS_MALFORMED;
    }
    length = strlen(text);
    wanted = strlen(part);
    *answer = wanted <= length && strcmp(text + length - wanted, part) == 0;
    return WEIVEL_STATUS_OK;
}

static weivel_status letter(void *context, const char *text, uint64_t at, uint32_t *answer, words_refusal *refusal) {
    (void)context;
    if (text == NULL || answer == NULL) {
        return WEIVEL_STATUS_MALFORMED;
    }
    if (at >= strlen(text)) {
        return refuse(refusal, "the text ends before that place", "ask for a place inside the text");
    }
    *answer = (unsigned char)text[at];
    return WEIVEL_STATUS_OK;
}

/** An answer is filled on ok alone, so `told` stays as it is when the listener stops. */
static weivel_status tell_each(const words_listener *listener, const char *text, char *word, uint64_t *told) {
    uint64_t heard = 0;
    const char *found;
    size_t length;
    while ((found = next_word(&text, &length)) != NULL) {
        weivel_status status;
        memcpy(word, found, length);
        word[length] = '\0';
        status = listener->hear(listener->context, word, heard);
        if (status != WEIVEL_STATUS_OK) {
            return status;
        }
        heard++;
    }
    if (listener->finish != NULL) {
        weivel_status status = listener->finish(listener->context, heard);
        if (status != WEIVEL_STATUS_OK) {
            return status;
        }
    }
    *told = heard;
    return WEIVEL_STATUS_OK;
}

/** The listener's `size` says which functions it has: one it was built without is NULL in our copy, and not called. */
static weivel_status tell(void *context, const char *text, const words_listener *listener, uint64_t *told) {
    words_listener own;
    char *word;
    weivel_status status;
    (void)context;
    if (text == NULL || listener == NULL || told == NULL || size_of(listener) < FIRST_SHAPE(words_listener, hear)) {
        return WEIVEL_STATUS_MALFORMED;
    }
    read_sized(&own, sizeof own, listener);
    if (own.hear == NULL) {
        return WEIVEL_STATUS_MALFORMED;
    }
    word = malloc(strlen(text) + 1);
    if (word == NULL) {
        return WEIVEL_STATUS_OUT_OF_MEMORY;
    }
    status = tell_each(&own, text, word, told);
    free(word);
    return status;
}

/** Frees what the answer holds and leaves it empty, its `size` kept; nothing for NULL or an empty one. */
static void release_count(void *context, words_count *answer) {
    static const words_count EMPTY = {0, 0, NULL, NULL, 0, NULL, NULL};
    words_count own;
    (void)context;
    if (answer == NULL || size_of(answer) < FIRST_SHAPE(words_count, storage)) {
        return;
    }
    read_sized(&own, sizeof own, answer);
    free(own.storage);
    write_sized(answer, &EMPTY, sizeof EMPTY);
}

/** A refusal's texts are constants, so there is nothing to free. */
static void release_refusal(void *context, words_refusal *refusal) {
    static const words_refusal EMPTY = {0, NULL, NULL, NULL};
    (void)context;
    if (refusal != NULL && size_of(refusal) >= FIRST_SHAPE(words_refusal, storage)) {
        write_sized(refusal, &EMPTY, sizeof EMPTY);
    }
}

static const words_table TABLE = {(uint32_t)sizeof(words_table),
                                  NULL,
                                  count,
                                  add,
                                  raise,
                                  name_order,
                                  begins,
                                  ends,
                                  letter,
                                  tell,
                                  release_count,
                                  release_refusal};

const char *words_contracts(void) {
    return words_text;
}

const void *words_table_of(void) {
    return &TABLE;
}
