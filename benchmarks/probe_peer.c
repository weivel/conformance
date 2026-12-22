#include "probe_peer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver_host.h"
#include "engine_probe.h"
#include "weivel/wire_driver.h"

#define SERVE_MILLISECONDS 120000u
#define ESCAPED_CHARACTER_LENGTH 6

/** `printed_label` is the label as its lines print it. */
struct probe_cursor {
    char *printed_label;
    double position;
};

static void heard(const char *what, const char *named) {
    if (named == NULL) {
        printf("%s\n", what);
    } else {
        printf("%s %s\n", what, named);
    }
    fflush(stdout);
}

/** The control character or line separator `text` starts with, its bytes counted in `length`, or 0 when none. */
static unsigned line_breaking_character(const unsigned char *text, size_t *length) {
    if (text[0] < 0x20 || text[0] == 0x7f) {
        *length = 1;
        return text[0];
    }
    if (text[0] == 0xc2 && text[1] >= 0x80 && text[1] <= 0x9f) {
        *length = 2;
        return text[1];
    }
    if (text[0] == 0xe2 && text[1] == 0x80 && (text[2] == 0xa8 || text[2] == 0xa9)) {
        *length = 3;
        return 0x2000u + (text[2] & 0x3fu);
    }
    return 0;
}

/** A copy of `text` that stays on one line, each control character as `\uXXXX` and each backslash doubled. */
static char *printed(const char *text) {
    const unsigned char *from = (const unsigned char *)text;
    char *made = malloc(strlen(text) * ESCAPED_CHARACTER_LENGTH + 1);
    char *to = made;
    if (made == NULL) {
        return NULL;
    }
    while (*from != '\0') {
        size_t length = 1;
        unsigned breaking = line_breaking_character(from, &length);
        if (breaking != 0) {
            to += snprintf(to, ESCAPED_CHARACTER_LENGTH + 1, "\\u%04x", breaking);
        } else {
            if (*from == '\\') {
                *to++ = '\\';
            }
            *to++ = (char)*from;
        }
        from += length;
    }
    *to = '\0';
    return made;
}

/** Prints the call's line with the name it was handed, or none when it is missing; 0 when memory ran out. */
static int heard_name(const char *what, const char *name) {
    char *line_name = name == NULL ? NULL : printed(name);
    if (name != NULL && line_name == NULL) {
        return 0;
    }
    heard(what, line_name);
    free(line_name);
    return 1;
}

static weivel_status refused(weivel_standard_service_refusal *refusal, const char *detail, const char *fix) {
    if (refusal != NULL) {
        refusal->detail = detail;
        refusal->fix = fix;
    }
    return WEIVEL_STATUS_REFUSED;
}

static weivel_status scalars(void *context, uint32_t flags, uint64_t big, int64_t delta, double ratio, size_t amount,
                             uint32_t *inverted, uint64_t *doubled, int64_t *negated, double *half, size_t *grown) {
    (void)context;
    heard("called scalars", NULL);
    *inverted = ~flags;
    *doubled = big * 2;
    *negated = -delta;
    *half = ratio / 2;
    *grown = amount + 1;
    return WEIVEL_STATUS_OK;
}

static weivel_status reflect(void *context, const probe_sample *sample, probe_reflection *reflection,
                             weivel_standard_service_refusal *refusal) {
    (void)context;
    heard("called reflect", NULL);
    if (sample == NULL) {
        return refused(refusal, "reflect was handed no sample", "hand the sample reflect answers");
    }
    reflection->sample = *sample;
    return WEIVEL_STATUS_OK;
}

static weivel_status tree(void *context, const weivel_standard_value *value, weivel_standard_value_tree *answered,
                          weivel_standard_service_refusal *refusal) {
    (void)context;
    heard("called tree", NULL);
    if (value == NULL) {
        return refused(refusal, "tree was handed no value", "hand the value tree answers");
    }
    answered->root = *value;
    return WEIVEL_STATUS_OK;
}

static int one_is_missing(const char *const *texts, size_t count) {
    size_t at;
    for (at = 0; at < count; at++) {
        if (texts[at] == NULL) {
            return 1;
        }
    }
    return 0;
}

/** Answers `key` when `keys` holds it, and refuses otherwise. */
static weivel_status find(void *context, const char *key, const char *const *keys, size_t key_count,
                          const uint8_t *bytes, size_t length, const char **found,
                          weivel_standard_service_refusal *refusal) {
    size_t at;
    (void)context;
    (void)bytes;
    (void)length;
    if (!heard_name("called find", key)) {
        return WEIVEL_STATUS_OUT_OF_MEMORY;
    }
    if (key == NULL) {
        return refused(refusal, "find was handed no key", "hand the key to find");
    }
    if (keys == NULL) {
        return refused(refusal, "find was handed no keys", "hand the keys to look in, an empty list for none");
    }
    if (one_is_missing(keys, key_count)) {
        return refused(refusal, "one of find's keys is missing", "hand keys that are all texts");
    }
    for (at = 0; at < key_count; at++) {
        if (strcmp(keys[at], key) == 0) {
            *found = key;
            return WEIVEL_STATUS_OK;
        }
    }
    return refused(refusal, "the key is not among the keys", "hand a key the keys hold");
}

/** Opens a walk at position 0, refusing a missing or an empty label. */
static weivel_status open_walk(void *context, const char *label, probe_cursor **cursor,
                               weivel_standard_service_refusal *refusal) {
    probe_cursor *made;
    (void)context;
    if (!heard_name("called open", label)) {
        return WEIVEL_STATUS_OUT_OF_MEMORY;
    }
    if (label == NULL || label[0] == '\0') {
        return refused(refusal, "a walk needs a label", "hand a label that is not empty");
    }
    made = malloc(sizeof *made);
    if (made == NULL || (made->printed_label = printed(label)) == NULL) {
        free(made);
        return WEIVEL_STATUS_OUT_OF_MEMORY;
    }
    made->position = 0;
    *cursor = made;
    return WEIVEL_STATUS_OK;
}

/**
 * Moves the walk on by the number of points it was handed and answers where it lands. The contract gives it no
 * refusal, so why it refuses goes to stderr.
 */
static weivel_status step(void *context, probe_cursor *cursor, const probe_point *points, size_t point_count,
                          double *position) {
    (void)context;
    (void)points;
    heard("called step", cursor == NULL ? NULL : cursor->printed_label);
    if (cursor == NULL) {
        fprintf(stderr, "step was handed no cursor; hand the cursor open answered\n");
        return WEIVEL_STATUS_REFUSED;
    }
    cursor->position += (double)point_count;
    *position = cursor->position;
    return WEIVEL_STATUS_OK;
}

static weivel_status outline(void *context, const probe_node *node, probe_outline *copy,
                             weivel_standard_service_refusal *refusal) {
    (void)context;
    if (!heard_name("called outline", node == NULL ? NULL : node->label)) {
        return WEIVEL_STATUS_OUT_OF_MEMORY;
    }
    if (node == NULL) {
        return refused(refusal, "outline was handed no node", "hand the node outline answers");
    }
    copy->root = *node;
    return WEIVEL_STATUS_OK;
}

static void release_reflection(void *context, probe_reflection *reflection) {
    (void)context;
    (void)reflection;
    heard("released reflection", NULL);
}

static void release_tree(void *context, weivel_standard_value_tree *answered) {
    (void)context;
    (void)answered;
    heard("released tree", NULL);
}

static void release_outline(void *context, probe_outline *copy) {
    (void)context;
    (void)copy;
    heard("released outline", NULL);
}

static void release_cursor(void *context, probe_cursor *cursor) {
    (void)context;
    if (cursor != NULL) {
        heard("released cursor", cursor->printed_label);
        free(cursor->printed_label);
        free(cursor);
    }
}

static void release_refusal(void *context, weivel_standard_service_refusal *refusal) {
    (void)context;
    (void)refusal;
    heard("released refusal", NULL);
}

probe probe_peer_provider(void) {
    probe made;
    memset(&made, 0, sizeof made);
    made.size = (uint32_t)sizeof made;
    made.reflect = reflect;
    made.tree = tree;
    made.find = find;
    made.scalars = scalars;
    made.open = open_walk;
    made.step = step;
    made.outline = outline;
    made.release_reflection = release_reflection;
    made.release_tree = release_tree;
    made.release_outline = release_outline;
    made.release_cursor = release_cursor;
    made.release_refusal = release_refusal;
    return made;
}

static int stands_nothing(size_t count, const weivel_standard_wire_driver_capability *capabilities,
                          uint64_t *entries) {
    (void)count;
    (void)capabilities;
    (void)entries;
    return 0;
}

int probe_peer_serve(const char *endpoint, const uint8_t *secret) {
    driver_host exporter;
    probe provider = probe_peer_provider();
    uint64_t export_id = 0;
    uint64_t provider_id = 0;
    int made = driver_host_make(&exporter, stands_nothing);
    int exported = made && engine_probe_export(weivel_standard_wire_driver_api(), driver_host_engine(&exporter),
                                               &provider, NULL, &export_id, &provider_id);
    int served = driver_host_serve(&exporter, exported, export_id, provider_id, endpoint, secret, SERVE_MILLISECONDS);
    driver_host_free(&exporter);
    return served;
}
