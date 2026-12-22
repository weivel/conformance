#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cross_process_platform.h"
#include "driver_host.h"
#include "engine_probe.h"
#include "probe.h"
#include "weivel/wire_driver.h"

#define CALLS_DEADLINE_MILLISECONDS 60000u
#define LINE_CAPACITY 256
#define LINES_CAPACITY 64

static const char *const EXPECTED_LINES[] = {
    "called reflect",    "released refusal",   "called tree",         "released refusal",
    "called find",       "released refusal",   "called find a",       "released refusal",
    "called find a",     "released refusal",   "called open",         "released refusal",
    "called step",       "called outline",     "released refusal",
    "called scalars",    "called reflect",     "released reflection", "called tree",
    "released tree",     "called find b",      "called find z",       "released refusal",
    "called open walk",  "called step walk",   "called step walk",    "released cursor walk",
    "called outline root", "released outline",
    "called open ",      "released refusal",
    "called open walk\\u000areleased cursor other", "called step walk\\u000areleased cursor other",
    "released cursor walk\\u000areleased cursor other",
    "called find \\u001b\\u007f\\u0085\\u2028\\u2029\\\\ \303\251", "released refusal",
    "called outline root\\u000d\\u000acalled scalars", "released outline"};
#define EXPECTED_LINE_COUNT (sizeof EXPECTED_LINES / sizeof EXPECTED_LINES[0])

static int failed(const char *what) {
    fprintf(stderr, "%s\n", what);
    return 0;
}

static int probe_among(size_t count, const weivel_standard_wire_driver_capability *capabilities, uint64_t *entries) {
    size_t at;
    for (at = 0; at < count; at++) {
        if (strcmp(capabilities[at].capability, ENGINE_PROBE_CAPABILITY) == 0) {
            entries[0] = capabilities[at].entry;
        }
    }
    return entries[0] != 0;
}

static int offers_every_operation(const probe *peer) {
    return (WEIVEL_STANDARD_OFFERS(probe, peer, scalars) && WEIVEL_STANDARD_OFFERS(probe, peer, reflect) &&
            WEIVEL_STANDARD_OFFERS(probe, peer, tree) && WEIVEL_STANDARD_OFFERS(probe, peer, find) &&
            WEIVEL_STANDARD_OFFERS(probe, peer, open) && WEIVEL_STANDARD_OFFERS(probe, peer, step) &&
            WEIVEL_STANDARD_OFFERS(probe, peer, outline)) ||
           failed("the peer does not offer every operation of the probe");
}

static int calls_scalars(const probe *peer) {
    uint32_t inverted = 0;
    uint64_t doubled = 0;
    int64_t negated = 0;
    double half = 0;
    size_t grown = 0;
    return (peer->scalars(peer->context, 5, 4, -7, 9.0, 2, &inverted, &doubled, &negated, &half, &grown) ==
                WEIVEL_STATUS_OK &&
            engine_probe_scalars_answered(5, 4, -7, 9.0, 2, inverted, doubled, negated, half, grown)) ||
           failed("scalars did not answer each scalar");
}

static int calls_reflect(const probe *peer) {
    probe_sample sample;
    probe_reflection reflection = WEIVEL_INIT(probe_reflection);
    int echoed;
    memset(&sample, 0, sizeof sample);
    sample.size = (uint32_t)sizeof sample;
    sample.label = "sample";
    echoed = peer->reflect(peer->context, &sample, &reflection, NULL) == WEIVEL_STATUS_OK &&
             reflection.sample.label != NULL && strcmp(reflection.sample.label, "sample") == 0;
    peer->release_reflection(peer->context, &reflection);
    return echoed || failed("reflect did not answer the sample it was handed");
}

static int calls_tree(const probe *peer) {
    weivel_standard_value text;
    weivel_standard_entry entry;
    weivel_standard_value record;
    weivel_standard_value_tree answered = WEIVEL_INIT(weivel_standard_value_tree);
    weivel_standard_service_refusal refusal = WEIVEL_INIT(weivel_standard_service_refusal);
    int echoed;
    memset(&text, 0, sizeof text);
    text.kind = WEIVEL_STANDARD_VALUE_TEXT;
    text.text = "v";
    text.length = 1;
    entry.key = "k";
    entry.key_length = 1;
    entry.value = text;
    memset(&record, 0, sizeof record);
    record.kind = WEIVEL_STANDARD_VALUE_RECORD;
    record.entries = &entry;
    record.count = 1;
    echoed = peer->tree(peer->context, &record, &answered, &refusal) == WEIVEL_STATUS_OK &&
             answered.root.kind == WEIVEL_STANDARD_VALUE_RECORD && answered.root.count == 1 &&
             strcmp(answered.root.entries[0].key, "k") == 0 && strcmp(answered.root.entries[0].value.text, "v") == 0;
    peer->release_tree(peer->context, &answered);
    return echoed || failed("tree did not answer the tree it was handed");
}

static int calls_find(const probe *peer) {
    static const char *const KEYS[2] = {"a", "b"};
    const char *found = NULL;
    weivel_standard_service_refusal refusal = WEIVEL_INIT(weivel_standard_service_refusal);
    int answered = peer->find(peer->context, "b", KEYS, 2, NULL, 0, &found, &refusal) == WEIVEL_STATUS_OK &&
                   found != NULL && strcmp(found, "b") == 0;
    int refused = peer->find(peer->context, "z", KEYS, 1, NULL, 0, &found, &refusal) == WEIVEL_STATUS_REFUSED &&
                  refusal.detail != NULL && strcmp(refusal.detail, "the key is not among the keys") == 0;
    if (refused) {
        peer->release_refusal(peer->context, &refusal);
    }
    return (answered || failed("find did not answer a key the keys hold")) &&
           (refused || failed("find did not refuse a key the keys do not hold, with why"));
}

static int calls_a_walk(const probe *peer) {
    static const probe_point POINTS[2] = {{"first", 1, 1.5}, {"second", 2, 2.5}};
    probe_cursor *cursor = NULL;
    double first = 0;
    double second = 0;
    int walked = peer->open(peer->context, "walk", &cursor, NULL) == WEIVEL_STATUS_OK && cursor != NULL &&
                 peer->step(peer->context, cursor, POINTS, 2, &first) == WEIVEL_STATUS_OK &&
                 peer->step(peer->context, cursor, POINTS, 1, &second) == WEIVEL_STATUS_OK && first == 2 &&
                 second == 3;
    if (cursor != NULL) {
        peer->release_cursor(peer->context, cursor);
    }
    return walked || failed("the walk did not open, step on by its points and keep its place");
}

static int calls_outline(const probe *peer) {
    probe_node inside;
    probe_node root;
    probe_outline copy = WEIVEL_INIT(probe_outline);
    int echoed;
    memset(&inside, 0, sizeof inside);
    inside.label = "inside";
    inside.depth = 1;
    memset(&root, 0, sizeof root);
    root.label = "root";
    root.content = &inside;
    root.content_count = 1;
    echoed = peer->outline(peer->context, &root, &copy, NULL) == WEIVEL_STATUS_OK && copy.root.label != NULL &&
             strcmp(copy.root.label, "root") == 0 && copy.root.content_count == 1 &&
             strcmp(copy.root.content[0].label, "inside") == 0 && copy.root.content[0].depth == 1;
    peer->release_outline(peer->context, &copy);
    return echoed || failed("outline did not answer the outline it was handed");
}

/** Holds one refusal to its detail and to having a fix, then releases it. */
static int refused_with(const probe *peer, weivel_status status, weivel_standard_service_refusal *refusal,
                        const char *detail) {
    int refused = status == WEIVEL_STATUS_REFUSED && refusal->detail != NULL &&
                  strcmp(refusal->detail, detail) == 0 && refusal->fix != NULL;
    if (!refused) {
        fprintf(stderr, "expected a refusal with a fix saying '%s', got status %d saying '%s'\n", detail, (int)status,
                refusal->detail == NULL ? "" : refusal->detail);
    }
    peer->release_refusal(peer->context, refusal);
    return refused;
}

static int refuses_a_missing_struct(const probe *peer) {
    probe_reflection reflection = WEIVEL_INIT(probe_reflection);
    weivel_standard_value_tree answered = WEIVEL_INIT(weivel_standard_value_tree);
    probe_outline copy = WEIVEL_INIT(probe_outline);
    weivel_standard_service_refusal refusal = WEIVEL_INIT(weivel_standard_service_refusal);
    int reflect = refused_with(peer, peer->reflect(peer->context, NULL, &reflection, &refusal), &refusal,
                               "reflect was handed no sample");
    int tree = refused_with(peer, peer->tree(peer->context, NULL, &answered, &refusal), &refusal,
                            "tree was handed no value");
    int outline = refused_with(peer, peer->outline(peer->context, NULL, &copy, &refusal), &refusal,
                               "outline was handed no node");
    return reflect && tree && outline;
}

static int refuses_a_missing_text(const probe *peer) {
    static const char *const KEYS[1] = {"a"};
    static const char *const MISSING_AMONG_KEYS[2] = {"a", NULL};
    const char *found = NULL;
    probe_cursor *cursor = NULL;
    weivel_standard_service_refusal refusal = WEIVEL_INIT(weivel_standard_service_refusal);
    int key = refused_with(peer, peer->find(peer->context, NULL, KEYS, 1, NULL, 0, &found, &refusal), &refusal,
                           "find was handed no key");
    int keys = refused_with(peer, peer->find(peer->context, "a", NULL, 0, NULL, 0, &found, &refusal), &refusal,
                            "find was handed no keys");
    int among = refused_with(peer, peer->find(peer->context, "a", MISSING_AMONG_KEYS, 2, NULL, 0, &found, &refusal),
                             &refusal, "one of find's keys is missing");
    int label = refused_with(peer, peer->open(peer->context, NULL, &cursor, &refusal), &refusal,
                             "a walk needs a label");
    return key && keys && among && label;
}

/** The contract gives `step` no refusal, so its status is all that crosses. */
static int refuses_a_missing_cursor(const probe *peer) {
    double position = 0;
    int refused = peer->step(peer->context, NULL, NULL, 0, &position) == WEIVEL_STATUS_REFUSED;
    peer->release_cursor(peer->context, NULL);
    return refused || failed("step did not refuse a missing cursor");
}

static int refuses_every_missing_input(const probe *peer) {
    int structs = refuses_a_missing_struct(peer);
    int texts = refuses_a_missing_text(peer);
    int cursor = refuses_a_missing_cursor(peer);
    return structs && texts && cursor;
}

static int refuses_an_empty_label(const probe *peer) {
    probe_cursor *cursor = NULL;
    weivel_standard_service_refusal refusal = WEIVEL_INIT(weivel_standard_service_refusal);
    return refused_with(peer, peer->open(peer->context, "", &cursor, &refusal), &refusal, "a walk needs a label");
}

/** Every name a line carries, holding line breaks, other control characters, a backslash and a letter past ASCII. */
static int calls_with_names_that_break_lines(const probe *peer) {
    static const char *const KEYS[1] = {"a"};
    static const char BREAKING_KEY[] = "\033\177\302\205\342\200\250\342\200\251\\ \303\251";
    const char *found = NULL;
    double position = 0;
    probe_cursor *cursor = NULL;
    probe_node root;
    probe_outline copy = WEIVEL_INIT(probe_outline);
    weivel_standard_service_refusal refusal = WEIVEL_INIT(weivel_standard_service_refusal);
    int walked = peer->open(peer->context, "walk\nreleased cursor other", &cursor, NULL) == WEIVEL_STATUS_OK &&
                 peer->step(peer->context, cursor, NULL, 0, &position) == WEIVEL_STATUS_OK;
    int searched = refused_with(peer, peer->find(peer->context, BREAKING_KEY, KEYS, 1, NULL, 0, &found, &refusal),
                                &refusal, "the key is not among the keys");
    int outlined;
    peer->release_cursor(peer->context, cursor);
    memset(&root, 0, sizeof root);
    root.label = "root\r\ncalled scalars";
    outlined = peer->outline(peer->context, &root, &copy, NULL) == WEIVEL_STATUS_OK && copy.root.label != NULL &&
               strcmp(copy.root.label, root.label) == 0;
    peer->release_outline(peer->context, &copy);
    return (walked && searched && outlined) || failed("a name holding control characters was not served as any other");
}

/** The missing inputs go first, so that every call after them shows the peer outlived them. */
static int calls_every_operation(const probe *peer) {
    int missing = refuses_every_missing_input(peer);
    int scalars = calls_scalars(peer);
    int reflect = calls_reflect(peer);
    int tree = calls_tree(peer);
    int find = calls_find(peer);
    int walk = calls_a_walk(peer);
    int outline = calls_outline(peer);
    int empty = refuses_an_empty_label(peer);
    int breaking = calls_with_names_that_break_lines(peer);
    return empty && breaking && missing && scalars && reflect && tree && find && walk && outline;
}

static int calls_the_peer(const char *endpoint, const uint8_t *secret) {
    const weivel_standard_wire_engine_functions *api = weivel_standard_wire_driver_api();
    driver_host importer;
    driver_host_watch watch;
    uint64_t connection = 0;
    const probe *peer = NULL;
    int usable = driver_host_make(&importer, probe_among) &&
                 api->contract(driver_host_engine(&importer), ENGINE_PROBE_CAPABILITY, wire_probe_description(),
                               NULL) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 driver_host_connect(&importer, NULL, endpoint, secret, "peer", &connection);
    if (usable && driver_host_watch_start(&watch, &importer, connection, CALLS_DEADLINE_MILLISECONDS, "the calls")) {
        usable = driver_host_await(&importer, &importer.entries[0], DRIVER_HOST_SETUP_MILLISECONDS) &&
                 api->stand_in(driver_host_engine(&importer), driver_host_read(&importer, &importer.entries[0]),
                               (const void **)&peer) == WEIVEL_STANDARD_WIRE_ENGINE_DONE &&
                 offers_every_operation(peer) && calls_every_operation(peer);
        driver_host_watch_stop(&watch);
    } else {
        usable = 0;
    }
    if (connection != 0 && !driver_host_end(&importer, connection, "the peer's probe")) {
        usable = 0;
    }
    driver_host_free(&importer);
    return usable;
}

static int compare_lines(const void *left, const void *right) {
    return strcmp(*(const char *const *)left, *(const char *const *)right);
}

/** Reads what the peer printed, piped in until it exits, and holds it to the lines expected in any order. */
static int heard_every_line(void) {
    static char read[LINES_CAPACITY][LINE_CAPACITY];
    const char *heard[LINES_CAPACITY];
    const char *expected[EXPECTED_LINE_COUNT];
    size_t count = 0;
    size_t at;
    int same;
    while (count < LINES_CAPACITY && fgets(read[count], LINE_CAPACITY, stdin) != NULL) {
        read[count][strcspn(read[count], "\r\n")] = '\0';
        printf("the peer printed: %s\n", read[count]);
        heard[count] = read[count];
        count++;
    }
    memcpy((void *)expected, (const void *)EXPECTED_LINES, sizeof expected);
    qsort((void *)heard, count, sizeof heard[0], compare_lines);
    qsort((void *)expected, EXPECTED_LINE_COUNT, sizeof expected[0], compare_lines);
    same = count == EXPECTED_LINE_COUNT;
    for (at = 0; same && at < count; at++) {
        same = strcmp(heard[at], expected[at]) == 0;
    }
    return same || failed("the peer did not print one line for each call and release made");
}

int main(int argument_count, char **arguments) {
    uint8_t secret[SERVER_SECRET_BYTES];
    int called;
    if (argument_count != 2 || !server_secret_from_environment(secret)) {
        fprintf(stderr, "usage: probe_peer_test <endpoint>, the secret in %s and the peer's output on stdin\n",
                SERVER_SECRET_VARIABLE);
        return 2;
    }
    called = calls_the_peer(arguments[1], secret);
    if (!heard_every_line() || !called) {
        return 1;
    }
    printf("the peer served every operation and printed every call and release\n");
    return 0;
}
