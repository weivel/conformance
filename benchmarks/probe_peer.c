#include "probe_peer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver_host.h"
#include "engine_probe.h"
#include "weivel/wire_driver.h"

#define SERVE_MILLISECONDS 120000u

struct probe_cursor {
    char *label;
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

static void refuse(weivel_standard_service_refusal *refusal, const char *detail, const char *fix) {
    if (refusal != NULL) {
        refusal->detail = detail;
        refusal->fix = fix;
    }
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
    (void)refusal;
    heard("called reflect", NULL);
    reflection->sample = *sample;
    return WEIVEL_STATUS_OK;
}

static weivel_status tree(void *context, const weivel_standard_value *value, weivel_standard_value_tree *answered,
                          weivel_standard_service_refusal *refusal) {
    (void)context;
    (void)refusal;
    heard("called tree", NULL);
    answered->root = *value;
    return WEIVEL_STATUS_OK;
}

/** Answers `key` when `keys` holds it, and refuses otherwise. */
static weivel_status find(void *context, const char *key, const char *const *keys, size_t key_count,
                          const uint8_t *bytes, size_t length, const char **found,
                          weivel_standard_service_refusal *refusal) {
    size_t at;
    (void)context;
    (void)bytes;
    (void)length;
    heard("called find", key);
    for (at = 0; at < key_count; at++) {
        if (strcmp(keys[at], key) == 0) {
            *found = key;
            return WEIVEL_STATUS_OK;
        }
    }
    refuse(refusal, "the key is not among the keys", "hand a key the keys hold");
    return WEIVEL_STATUS_REFUSED;
}

static char *copied(const char *text) {
    size_t length = strlen(text);
    char *copy = malloc(length + 1);
    if (copy != NULL) {
        memcpy(copy, text, length + 1);
    }
    return copy;
}

/** Opens a walk at position 0, refusing an empty label. */
static weivel_status open_walk(void *context, const char *label, probe_cursor **cursor,
                               weivel_standard_service_refusal *refusal) {
    probe_cursor *made;
    (void)context;
    heard("called open", label);
    if (label[0] == '\0') {
        refuse(refusal, "a walk needs a label", "hand a label that is not empty");
        return WEIVEL_STATUS_REFUSED;
    }
    made = malloc(sizeof *made);
    if (made == NULL || (made->label = copied(label)) == NULL) {
        free(made);
        return WEIVEL_STATUS_OUT_OF_MEMORY;
    }
    made->position = 0;
    *cursor = made;
    return WEIVEL_STATUS_OK;
}

/** Moves the walk on by the number of points it was handed and answers where it lands. */
static weivel_status step(void *context, probe_cursor *cursor, const probe_point *points, size_t point_count,
                          double *position) {
    (void)context;
    (void)points;
    heard("called step", cursor->label);
    cursor->position += (double)point_count;
    *position = cursor->position;
    return WEIVEL_STATUS_OK;
}

static weivel_status outline(void *context, const probe_node *node, probe_outline *copy,
                             weivel_standard_service_refusal *refusal) {
    (void)context;
    (void)refusal;
    heard("called outline", node->label);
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
        heard("released cursor", cursor->label);
        free(cursor->label);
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
