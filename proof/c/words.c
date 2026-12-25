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

static weivel_status refuse(words_refusal *refusal, const char *detail, const char *fix) {
    if (refusal != NULL && refusal->size >= sizeof *refusal) {
        refusal->detail = detail;
        refusal->fix = fix;
    }
    return WEIVEL_STATUS_REFUSED;
}

/** Fills the lengths, room for each of which was made, and copies the first of the longest words into `longest`. */
static void measure(const char *text, uint32_t *lengths, char *longest) {
    const char *word;
    const char *found = text;
    size_t most = 0;
    size_t length;
    size_t at = 0;
    while ((word = next_word(&text, &length)) != NULL) {
        lengths[at++] = (uint32_t)length;
        if (length > most) {
            most = length;
            found = word;
        }
    }
    memcpy(longest, found, most);
    longest[most] = '\0';
}

static weivel_status count(void *context, const char *text, words_count *answer, words_refusal *refusal) {
    size_t words = count_words(text);
    uint32_t *lengths;
    char *longest;
    (void)context;
    if (words == 0) {
        return refuse(refusal, "the text holds no word", "hand in a text with a word");
    }
    if (answer->size < sizeof *answer) {
        return WEIVEL_STATUS_MALFORMED;
    }
    lengths = malloc(words * sizeof *lengths + strlen(text) + 1);
    if (lengths == NULL) {
        return WEIVEL_STATUS_OUT_OF_MEMORY;
    }
    longest = (char *)(lengths + words);
    measure(text, lengths, longest);
    answer->words = words;
    answer->longest = longest;
    answer->lengths = lengths;
    answer->length_count = words;
    answer->storage = lengths;
    return WEIVEL_STATUS_OK;
}

static weivel_status add(void *context, const words_weight *weights, size_t weight_count, words_weight *sum) {
    static const words_weight NOTHING = {0, 0, 0, 0, 0, NULL};
    size_t at;
    (void)context;
    *sum = NOTHING;
    for (at = 0; at < weight_count; at++) {
        sum->narrow += weights[at].narrow;
        sum->wide += weights[at].wide;
        sum->negative += weights[at].negative;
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
    *narrow_raised = narrow + 1;
    *wide_raised = wide + 1;
    *negative_raised = negative + 1;
    *real_raised = real + 1;
    *place_raised = place + 1;
    return WEIVEL_STATUS_OK;
}

static weivel_status name_order(void *context, uint32_t order, const char **name) {
    (void)context;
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
    *answer = strncmp(text, part, strlen(part)) == 0;
    return WEIVEL_STATUS_OK;
}

static weivel_status ends(void *context, const char *text, const char *part, uint32_t *answer) {
    size_t length = strlen(text);
    size_t wanted = strlen(part);
    (void)context;
    *answer = wanted <= length && strcmp(text + length - wanted, part) == 0;
    return WEIVEL_STATUS_OK;
}

static weivel_status letter(void *context, const char *text, uint64_t at, uint32_t *answer, words_refusal *refusal) {
    (void)context;
    if (at >= strlen(text)) {
        return refuse(refusal, "the text ends before that place", "ask for a place inside the text");
    }
    *answer = (unsigned char)text[at];
    return WEIVEL_STATUS_OK;
}

static weivel_status tell(void *context, const char *text, const words_listener *listener, uint64_t *told) {
    char *word = malloc(strlen(text) + 1);
    const char *found;
    size_t length;
    weivel_status status = word == NULL ? WEIVEL_STATUS_OUT_OF_MEMORY : WEIVEL_STATUS_OK;
    (void)context;
    *told = 0;
    while (status == WEIVEL_STATUS_OK && (found = next_word(&text, &length)) != NULL) {
        memcpy(word, found, length);
        word[length] = '\0';
        status = listener->hear(listener->context, word, *told);
        *told += status == WEIVEL_STATUS_OK;
    }
    free(word);
    return status;
}

static void release_count(void *context, words_count *answer) {
    static const words_count EMPTY = {(uint32_t)sizeof(words_count), 0, NULL, NULL, 0, NULL};
    (void)context;
    free(answer->storage);
    *answer = EMPTY;
}

/** A refusal's texts are constants, so there is nothing to free. */
static void release_refusal(void *context, words_refusal *refusal) {
    static const words_refusal EMPTY = {(uint32_t)sizeof(words_refusal), NULL, NULL, NULL};
    (void)context;
    *refusal = EMPTY;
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
