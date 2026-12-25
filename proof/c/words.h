#ifndef WORDS_H
#define WORDS_H

/**
 * @file
 * The words service as an author in C declares it. weivel-describe makes `proof/words.contracts` of this header, which
 * a test holds it to.
 */

#include <stddef.h>
#include <stdint.h>

#include "weivel/core.h"

typedef enum words_order { WORDS_ASCENDING = 1, WORDS_DESCENDING = 2 } words_order;

/**
 * What `count` answers. First shape ends at `storage`;
 * `shortest` came later, and an older caller has no place for it.
 */
typedef struct words_count {
    uint32_t size;
    uint64_t words;
    const char *longest;
    /** How long each word is, in order. */
    const uint32_t *lengths;
    size_t length_count;
    void *storage;
    const char *shortest;
} words_count;

/** One number of each width, and a name. */
typedef struct words_weight {
    uint32_t narrow;
    uint64_t wide;
    int64_t negative;
    double real;
    size_t place;
    const char *name;
} words_weight;

/** First shape ends at `storage`. */
typedef struct words_refusal {
    uint32_t size;
    const char *detail;
    const char *fix;
    void *storage;
} words_refusal;

/**
 * What a caller hears each word with. First shape ends at `hear`;
 * `finish` came later, so a listener may not have it.
 */
typedef struct words_listener {
    uint32_t size;
    void *context;
    weivel_status (*hear)(void *context, const char *word, uint64_t at);
    /** Called once after the last word, when every one was heard. */
    weivel_status (*finish)(void *context, uint64_t told);
} words_listener;

/** First shape ends at `release_refusal`. @revision 1 */
typedef struct words_table {
    uint32_t size;
    void *context;
    /** Counts the words between blanks, and refuses a text without one. */
    weivel_status (*count)(void *context, const char *text, words_count *answer, words_refusal *refusal);
    /** Adds up each number of the weights; the sum has the name of the last. */
    weivel_status (*add)(void *context, const words_weight *weights, size_t weight_count, words_weight *sum);
    /** Answers each number one higher. */
    weivel_status (*raise)(void *context, uint32_t narrow, uint64_t wide, int64_t negative, double real, size_t place,
                           uint32_t *narrow_raised, uint64_t *wide_raised, int64_t *negative_raised,
                           double *real_raised, size_t *place_raised);
    /**
     * The name of an order, or NONE for a number that is none.
     *
     * @param order a words_order.
     */
    weivel_status (*name_order)(void *context, uint32_t order, const char **name);
    /** 1 when the text begins with the part, else 0. */
    weivel_status (*begins)(void *context, const char *text, const char *part, uint32_t *answer);
    /** 1 when the text ends with the part, else 0. */
    weivel_status (*ends)(void *context, const char *text, const char *part, uint32_t *answer);
    /** The byte at a place of the text, and a refusal past its end. */
    weivel_status (*letter)(void *context, const char *text, uint64_t at, uint32_t *letter, words_refusal *refusal);
    /**
     * Tells the listener each word in turn, and stops with the status of the first call that is not OK.
     *
     * @borrows the listener is called during the call only.
     */
    weivel_status (*tell)(void *context, const char *text, const words_listener *listener, uint64_t *told);
    void (*release_count)(void *context, words_count *answer);
    void (*release_refusal)(void *context, words_refusal *refusal);
} words_table;

#endif
