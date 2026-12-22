#include "benchmark_samples.h"
#include "cross_process_platform.h"
#include "engine_rows.h"
#include "probe_peer.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <weivel/wire.h>
#include <weivel/wire_endpoint.h>

#define EXIT_OVER_BUDGET 1
#define EXIT_UNUSABLE 2

#define SMALL_PAYLOAD_BYTES 64
#define SMALL_WARMUP_ROUND_TRIPS 200
#define SMALL_ROUND_TRIPS 2000
#define LARGE_PAYLOAD_BYTES (1024 * 1024)
#define LARGE_WARMUP_ROUND_TRIPS 5
#define LARGE_ROUND_TRIPS 100

#define CONNECT_DEADLINE_MILLISECONDS 10000u
#define CONNECT_RETRY_MILLISECONDS 5u
#define SERVER_EXIT_MILLISECONDS 10000u
#define ROUND_TRIPS_DEADLINE_MILLISECONDS 60000u

#define MEASURE_COUNT 10
#define REQUIRED_MEASURE_COUNT 3
#define PLATFORM_COUNT 3
#define BUDGET_LINE_CAPACITY 256

/** The bare transport's three measures, which every budget holds, then the engine's, which a budget may not hold. */
enum {
    ROUND_TRIP_64_MEDIAN,
    ROUND_TRIP_64_P99,
    ROUND_TRIP_1MIB_MEDIAN,
    ENGINE_LOOPBACK,
    ENGINE_ROUND_TRIP_64,
    ENGINE_ROUND_TRIP_64_P99,
    ENGINE_ROUND_TRIP_1MIB,
    ENGINE_CALLBACK,
    ENGINE_PIPELINED,
    ENGINE_OVER_TRANSPORT
};

static const char *const MEASURES[MEASURE_COUNT] = {
    "round-trip-64-median",     "round-trip-64-p99",      "round-trip-1mib-median", "engine-loopback",
    "engine-round-trip-64",     "engine-round-trip-64-p99", "engine-round-trip-1mib", "engine-callback",
    "engine-pipelined",         "engine-over-transport"};
static const char *const PLATFORMS[PLATFORM_COUNT] = {"linux", "windows", "macos"};

/** Each repetition's reading of every row but the ratio, and what the row reports: its fastest, the ratio of those. */
typedef struct {
    double repetitions[MEASURE_COUNT][REPETITIONS];
    double nanoseconds[MEASURE_COUNT];
} measurement;

typedef struct {
    double nanoseconds[MEASURE_COUNT];
    int given[MEASURE_COUNT][PLATFORM_COUNT];
} budget;

/** One whole CALL frame, its header and a payload of the size measured. */
typedef struct {
    uint8_t *bytes;
    size_t length;
} frame;

static weivel_standard_wire_session session_of(const uint8_t *secret) {
    weivel_standard_wire_session session = WEIVEL_INIT(weivel_standard_wire_session);
    session.secret = secret;
    session.secret_length = SERVER_SECRET_BYTES;
    return session;
}

static weivel_standard_wire_connection *accept_one(const char *endpoint, const uint8_t *secret) {
    weivel_standard_wire_session session = session_of(secret);
    weivel_standard_wire_listener *listener = NULL;
    weivel_standard_wire_connection *connection = NULL;
    if (weivel_standard_wire_listen(endpoint, &listener, NULL) != WEIVEL_STANDARD_WIRE_DONE) {
        fprintf(stderr, "the server cannot listen at %s\n", endpoint);
        return NULL;
    }
    if (weivel_standard_wire_accept(listener, &connection, NULL) != WEIVEL_STANDARD_WIRE_DONE ||
        weivel_standard_wire_handshake(connection, &session, NULL) != WEIVEL_STANDARD_WIRE_DONE) {
        fprintf(stderr, "the server's connection was refused or broken\n");
        weivel_standard_wire_connection_close(connection);
        connection = NULL;
    }
    weivel_standard_wire_listener_close(listener);
    return connection;
}

static int echo_until_closed(weivel_standard_wire_connection *connection) {
    weivel_standard_wire_buffer received = WEIVEL_INIT(weivel_standard_wire_buffer);
    weivel_standard_wire_outcome outcome;
    while ((outcome = weivel_standard_wire_read_frame(connection, NULL, &received)) == WEIVEL_STANDARD_WIRE_DONE) {
        if (weivel_standard_wire_write_frame(connection, received.bytes, received.length) !=
            WEIVEL_STANDARD_WIRE_DONE) {
            outcome = WEIVEL_STANDARD_WIRE_BROKEN;
            break;
        }
    }
    weivel_standard_wire_buffer_release(&received);
    return outcome == WEIVEL_STANDARD_WIRE_END_OF_STREAM;
}

static int serve(const char *endpoint, const uint8_t *secret) {
    weivel_standard_wire_connection *connection = accept_one(endpoint, secret);
    int ended_cleanly = connection != NULL && echo_until_closed(connection);
    weivel_standard_wire_connection_close(connection);
    return ended_cleanly;
}

static void put_u32(uint8_t *at, uint32_t value) {
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
    at[2] = (uint8_t)(value >> 16);
    at[3] = (uint8_t)(value >> 24);
}

/** A CALL frame of call id 1 and operation 0, as weivel/wire.h lays a frame out, its payload a repeating pattern. */
static int frame_make(frame *made, size_t payload_bytes) {
    size_t at;
    made->length = WEIVEL_STANDARD_WIRE_HEADER_SIZE + payload_bytes;
    made->bytes = calloc(1, made->length);
    if (made->bytes == NULL) {
        return 0;
    }
    put_u32(made->bytes, (uint32_t)(made->length - 4));
    put_u32(made->bytes + 4, WEIVEL_STANDARD_WIRE_CALL);
    put_u32(made->bytes + 8, 1);
    for (at = WEIVEL_STANDARD_WIRE_HEADER_SIZE; at < made->length; at++) {
        made->bytes[at] = (uint8_t)(at * 31u);
    }
    return 1;
}

static int connect_to(server_process *server, weivel_standard_wire_connection **connection) {
    weivel_standard_wire_session session = session_of(server->secret);
    unsigned waited;
    for (waited = 0; waited < CONNECT_DEADLINE_MILLISECONDS && server_is_running(server);
         waited += CONNECT_RETRY_MILLISECONDS) {
        if (weivel_standard_wire_connect(server->endpoint, &session, connection, NULL) == WEIVEL_STANDARD_WIRE_DONE) {
            return 1;
        }
        platform_pause(CONNECT_RETRY_MILLISECONDS);
    }
    fprintf(stderr, "no connection to the server at %s\n", server->endpoint);
    return 0;
}

static int round_trip(weivel_standard_wire_connection *connection, const frame *sent,
                      weivel_standard_wire_buffer *received) {
    return weivel_standard_wire_write_frame(connection, sent->bytes, sent->length) == WEIVEL_STANDARD_WIRE_DONE &&
           weivel_standard_wire_read_frame(connection, NULL, received) == WEIVEL_STANDARD_WIRE_DONE &&
           received->length == sent->length;
}

static int warm_up(weivel_standard_wire_connection *connection, const frame *sent,
                   weivel_standard_wire_buffer *received, int round_trips) {
    int done;
    for (done = 0; done < round_trips; done++) {
        if (!round_trip(connection, sent, received)) {
            return 0;
        }
    }
    return memcmp(received->bytes, sent->bytes, sent->length) == 0;
}

/** Times each round trip of a warm connection; `samples` sorted on success. */
static int time_round_trips(weivel_standard_wire_connection *connection, size_t payload_bytes, int warmup,
                            int count, double *samples) {
    weivel_standard_wire_buffer received = WEIVEL_INIT(weivel_standard_wire_buffer);
    frame sent = {NULL, 0};
    int usable = frame_make(&sent, payload_bytes) && warm_up(connection, &sent, &received, warmup);
    int done;
    for (done = 0; usable && done < count; done++) {
        double start = platform_now_nanoseconds();
        usable = round_trip(connection, &sent, &received);
        samples[done] = platform_now_nanoseconds() - start;
        usable = usable && start > 0 && samples[done] > 0;
    }
    weivel_standard_wire_buffer_release(&received);
    free(sent.bytes);
    if (usable) {
        samples_sort(samples, count);
    }
    return usable;
}

static int measure_repetition(weivel_standard_wire_connection *connection, double *small, double *large,
                              measurement *result, int repetition) {
    if (!time_round_trips(connection, SMALL_PAYLOAD_BYTES, SMALL_WARMUP_ROUND_TRIPS, SMALL_ROUND_TRIPS, small) ||
        !time_round_trips(connection, LARGE_PAYLOAD_BYTES, LARGE_WARMUP_ROUND_TRIPS, LARGE_ROUND_TRIPS, large)) {
        return 0;
    }
    result->repetitions[ROUND_TRIP_64_MEDIAN][repetition] = samples_percentile(small, SMALL_ROUND_TRIPS, 0.50);
    result->repetitions[ROUND_TRIP_64_P99][repetition] = samples_percentile(small, SMALL_ROUND_TRIPS, 0.99);
    result->repetitions[ROUND_TRIP_1MIB_MEDIAN][repetition] = samples_percentile(large, LARGE_ROUND_TRIPS, 0.50);
    return 1;
}

static int measure_connection(weivel_standard_wire_connection *connection, measurement *result) {
    double *small = malloc(sizeof(double) * SMALL_ROUND_TRIPS);
    double *large = malloc(sizeof(double) * LARGE_ROUND_TRIPS);
    int usable = small != NULL && large != NULL;
    int repetition;
    for (repetition = 0; usable && repetition < REPETITIONS; repetition++) {
        usable = measure_repetition(connection, small, large, result, repetition);
    }
    free(small);
    free(large);
    return usable;
}

static void interrupt_round_trips(void *connection) {
    fprintf(stderr, "the round trips took over %u ms, so the server is taken as hung\n",
            ROUND_TRIPS_DEADLINE_MILLISECONDS);
    weivel_standard_wire_interrupt(connection);
}

/**
 * Measures under a watchdog that interrupts the connection, since a read has no deadline of its own and a hung server
 * would otherwise hang the gate, a bare CI step, for ever.
 */
static int measure_watched(weivel_standard_wire_connection *connection, measurement *result) {
    platform_watchdog *watchdog =
        platform_watchdog_start(ROUND_TRIPS_DEADLINE_MILLISECONDS, interrupt_round_trips, connection);
    int usable = watchdog != NULL && measure_connection(connection, result);
    platform_watchdog_stop(watchdog);
    return usable;
}

static int measure_transport(measurement *result) {
    server_process server;
    weivel_standard_wire_connection *connection = NULL;
    int usable = server_prepare(&server) && server_start(&server, "serve", serve) &&
                 connect_to(&server, &connection) && measure_watched(connection, result);
    weivel_standard_wire_connection_close(connection);
    if (!server_finish(&server, SERVER_EXIT_MILLISECONDS)) {
        fprintf(stderr, "the server did not end cleanly (exit %d)\n", server.exit_code);
        usable = 0;
    }
    return usable;
}

static void copy_repetitions(double *into, const double *from) {
    memcpy(into, from, sizeof(double) * REPETITIONS);
}

static int measure_engine(measurement *result) {
    engine_round_trips round_trips;
    int usable = engine_round_trips_measure(&round_trips) &&
                 engine_loopback_measure(result->repetitions[ENGINE_LOOPBACK]);
    if (usable) {
        copy_repetitions(result->repetitions[ENGINE_ROUND_TRIP_64], round_trips.small_median);
        copy_repetitions(result->repetitions[ENGINE_ROUND_TRIP_64_P99], round_trips.small_p99);
        copy_repetitions(result->repetitions[ENGINE_ROUND_TRIP_1MIB], round_trips.large_median);
        copy_repetitions(result->repetitions[ENGINE_CALLBACK], round_trips.callback_median);
        copy_repetitions(result->repetitions[ENGINE_PIPELINED], round_trips.pipelined_per_call);
    }
    return usable;
}

/** Every row reports its fastest repetition, the p99 rows their lowest p99, and the ratio is of the reported values. */
static void report_fastest(measurement *result) {
    size_t at;
    for (at = 0; at < MEASURE_COUNT; at++) {
        if (at != ENGINE_OVER_TRANSPORT) {
            result->nanoseconds[at] = samples_fastest(result->repetitions[at], REPETITIONS);
        }
    }
    result->nanoseconds[ENGINE_OVER_TRANSPORT] =
        result->nanoseconds[ENGINE_ROUND_TRIP_64] / result->nanoseconds[ROUND_TRIP_64_MEDIAN];
}

/**
 * Measures the bare transport before the engine: on Linux and macOS each server is a fork, and the bare server is
 * forked while this process still runs no thread of its own.
 */
static int measure_into(measurement *result) {
    int usable = measure_transport(result) && measure_engine(result);
    if (usable) {
        report_fastest(result);
    }
    return usable;
}

static void print_value(const char *name, size_t at, double value) {
    if (at == ENGINE_OVER_TRANSPORT) {
        printf("%s %.3f\n", name, value);
    } else {
        printf("%s %.0f\n", name, value);
    }
}

static void print_repetitions(const char *name, const double *repetitions) {
    int repetition;
    printf("repetitions %s", name);
    for (repetition = 0; repetition < REPETITIONS; repetition++) {
        printf(" %.0f", repetitions[repetition]);
    }
    printf("\n");
}

static void print_measurement(const measurement *result) {
    size_t at;
    printf("platform %s\n", platform_name());
    printf("repetitions_a_row %d\n", REPETITIONS);
    printf("payload_bytes_small %d\n", SMALL_PAYLOAD_BYTES);
    printf("round_trips_small %d\n", SMALL_ROUND_TRIPS);
    printf("warmup_round_trips_small %d\n", SMALL_WARMUP_ROUND_TRIPS);
    printf("payload_bytes_large %d\n", LARGE_PAYLOAD_BYTES);
    printf("round_trips_large %d\n", LARGE_ROUND_TRIPS);
    printf("warmup_round_trips_large %d\n", LARGE_WARMUP_ROUND_TRIPS);
    printf("engine_calls_small %d\n", ENGINE_CALLS);
    printf("engine_warmup_calls_small %d\n", ENGINE_WARMUP_CALLS);
    printf("engine_calls_large %d\n", ENGINE_LARGE_CALLS);
    printf("engine_warmup_calls_large %d\n", ENGINE_LARGE_WARMUP_CALLS);
    printf("engine_pipelined_in_flight %d\n", ENGINE_PIPELINED_IN_FLIGHT);
    printf("engine_pipelined_calls_per_thread %d\n", ENGINE_PIPELINED_CALLS);
    printf("engine_pipelined_calls_a_second %.0f\n", 1e9 / result->nanoseconds[ENGINE_PIPELINED]);
    for (at = 0; at < MEASURE_COUNT; at++) {
        print_value(MEASURES[at], at, result->nanoseconds[at]);
        if (at != ENGINE_OVER_TRANSPORT) {
            print_repetitions(MEASURES[at], result->repetitions[at]);
        }
    }
}

static int index_of(const char *const *names, int count, const char *name) {
    int at;
    for (at = 0; at < count; at++) {
        if (strcmp(names[at], name) == 0) {
            return at;
        }
    }
    return -1;
}

/** Digits, then at most one `.` and more digits: no sign, exponent, hex or space. */
static int is_plain_decimal(const char *text) {
    const char *dot = strchr(text, '.');
    size_t whole = strspn(text, "0123456789");
    if (whole == 0) {
        return 0;
    }
    if (dot == NULL) {
        return text[whole] == '\0';
    }
    return text + whole == dot && dot[1] != '\0' && dot[1 + strspn(dot + 1, "0123456789")] == '\0';
}

/** Cuts the line's end, `\n` or `\r\n`, and splits it at single spaces into exactly three fields. */
static int split_budget_line(char *line, char **fields) {
    size_t length = strcspn(line, "\r\n");
    char *space;
    int at;
    if (strcmp(line + length, "") != 0 && strcmp(line + length, "\n") != 0 && strcmp(line + length, "\r\n") != 0) {
        return 0;
    }
    line[length] = '\0';
    for (at = 0; at < 2; at++) {
        fields[at] = line;
        space = strchr(line, ' ');
        if (space == NULL || space == line) {
            return 0;
        }
        *space = '\0';
        line = space + 1;
    }
    fields[2] = line;
    return *line != '\0' && strchr(line, ' ') == NULL;
}

/**
 * Reads `<measure> <platform> <number>`, nanoseconds or a ratio, keeping this platform's number; 0 for any other
 * line. The number is a plain decimal of at least 1, so a hex float or a figure that prints as 0 is refused rather than
 * gated against.
 */
static int read_budget_line(char *line, budget *read) {
    char *fields[3];
    double nanoseconds;
    int measure_at;
    int platform_at;
    if (!split_budget_line(line, fields) || !is_plain_decimal(fields[2])) {
        return 0;
    }
    nanoseconds = strtod(fields[2], NULL);
    measure_at = index_of(MEASURES, MEASURE_COUNT, fields[0]);
    platform_at = index_of(PLATFORMS, PLATFORM_COUNT, fields[1]);
    if (measure_at < 0 || platform_at < 0 || !isfinite(nanoseconds) || nanoseconds < 1 ||
        read->given[measure_at][platform_at]) {
        return 0;
    }
    read->given[measure_at][platform_at] = 1;
    if (strcmp(fields[1], platform_name()) == 0) {
        read->nanoseconds[measure_at] = nanoseconds;
    }
    return 1;
}

static int read_budget_lines(FILE *file, const char *path, budget *read) {
    char line[BUDGET_LINE_CAPACITY];
    int number = 0;
    while (fgets(line, sizeof line, file) != NULL) {
        number++;
        if (strchr(line, '\n') == NULL && !feof(file)) {
            fprintf(stderr, "%s:%d is longer than a budget line\n", path, number);
            return 0;
        }
        if (!read_budget_line(line, read)) {
            fprintf(stderr, "%s:%d must read <measure> <platform> <number>, one space apart, the number a plain "
                            "decimal of at least 1, each measure and platform known and given once\n", path, number);
            return 0;
        }
    }
    return 1;
}

static int given_anywhere(const budget *read, int measure_at) {
    int platform_at;
    for (platform_at = 0; platform_at < PLATFORM_COUNT; platform_at++) {
        if (read->given[measure_at][platform_at]) {
            return 1;
        }
    }
    return 0;
}

/**
 * Every bare measure needs this platform's line. An engine measure needs one only once any platform has one: it ships
 * with none until CI has read every runner (rev 23), and once carried it is carried on every platform.
 */
static int holds_this_platform(const budget *read, const char *path) {
    int platform_at = index_of(PLATFORMS, PLATFORM_COUNT, platform_name());
    int measure_at;
    for (measure_at = 0; measure_at < MEASURE_COUNT; measure_at++) {
        int required = measure_at < REQUIRED_MEASURE_COUNT || given_anywhere(read, measure_at);
        if (required && !read->given[measure_at][platform_at]) {
            fprintf(stderr, "%s holds no line for %s on %s\n", path, MEASURES[measure_at], platform_name());
            return 0;
        }
    }
    return 1;
}

static int read_budget(const char *path, budget *read) {
    FILE *file = fopen(path, "r");
    int lines_read;
    memset(read, 0, sizeof *read);
    if (file == NULL) {
        fprintf(stderr, "budget file %s cannot be opened\n", path);
        return 0;
    }
    lines_read = read_budget_lines(file, path, read);
    fclose(file);
    return lines_read && holds_this_platform(read, path);
}

static int run_measure(void) {
    measurement result;
    if (!measure_into(&result)) {
        fprintf(stderr, "the measurement read nothing\n");
        return EXIT_UNUSABLE;
    }
    print_measurement(&result);
    return 0;
}

static int run_gate(const char *budget_path) {
    budget allowed;
    measurement result;
    int over = 0;
    size_t at;
    if (!read_budget(budget_path, &allowed)) {
        return EXIT_UNUSABLE;
    }
    if (!measure_into(&result)) {
        fprintf(stderr, "the measurement read nothing\n");
        return EXIT_UNUSABLE;
    }
    print_measurement(&result);
    for (at = 0; at < MEASURE_COUNT; at++) {
        if (!given_anywhere(&allowed, (int)at)) {
            printf("budget %s none\n", MEASURES[at]);
            continue;
        }
        printf("budget ");
        print_value(MEASURES[at], at, allowed.nanoseconds[at]);
        if (result.nanoseconds[at] > allowed.nanoseconds[at]) {
            fprintf(stderr, at == ENGINE_OVER_TRANSPORT ? "%s %.3f is over its budget of %.3f\n"
                                                        : "%s %.0f ns is over the budget of %.0f ns\n",
                    MEASURES[at], result.nanoseconds[at], allowed.nanoseconds[at]);
            over = 1;
        }
    }
    return over ? EXIT_OVER_BUDGET : 0;
}

static int run_server(const char *endpoint, server_serve serving) {
    uint8_t secret[SERVER_SECRET_BYTES];
    if (!server_secret_from_environment(secret)) {
        fprintf(stderr, "the server was handed no secret in %s\n", SERVER_SECRET_VARIABLE);
        return EXIT_UNUSABLE;
    }
    return serving(endpoint, secret) ? 0 : EXIT_UNUSABLE;
}

static void print_called_row(const char *name, const double *repetitions) {
    printf("%s %.0f\n", name, samples_fastest(repetitions, REPETITIONS));
    print_repetitions(name, repetitions);
}

/**
 * Measures a call into another program's export at `endpoint`, the secret handed in SERVER_SECRET_VARIABLE as the
 * servers' is, so a language's harness can time a C caller in another process against its own host.
 */
static int run_call(const char *endpoint) {
    uint8_t secret[SERVER_SECRET_BYTES];
    engine_calls result;
    if (!server_secret_from_environment(secret)) {
        fprintf(stderr, "the caller was handed no secret in %s\n", SERVER_SECRET_VARIABLE);
        return EXIT_UNUSABLE;
    }
    if (!engine_calls_measure(endpoint, secret, &result)) {
        fprintf(stderr, "the calls read nothing\n");
        return EXIT_UNUSABLE;
    }
    printf("platform %s\n", platform_name());
    printf("repetitions_a_row %d\n", REPETITIONS);
    printf("engine_calls_small %d\n", ENGINE_CALLS);
    printf("engine_warmup_calls_small %d\n", ENGINE_WARMUP_CALLS);
    print_called_row("call-round-trip-64", result.scalars_median);
    if (result.callback_measured) {
        print_called_row("call-callback", result.callback_median);
    }
    return 0;
}

int main(int argument_count, char **arguments) {
    if (argument_count == 2 && strcmp(arguments[1], "measure") == 0) {
        return run_measure();
    }
    if (argument_count == 3 && strcmp(arguments[1], "gate") == 0) {
        return run_gate(arguments[2]);
    }
    if (argument_count == 3 && strcmp(arguments[1], "serve") == 0) {
        return run_server(arguments[2], serve);
    }
    if (argument_count == 3 && strcmp(arguments[1], "serve-engine") == 0) {
        return run_server(arguments[2], engine_serve);
    }
    if (argument_count == 3 && strcmp(arguments[1], "serve-probe") == 0) {
        return run_server(arguments[2], probe_peer_serve);
    }
    if (argument_count == 3 && strcmp(arguments[1], "call") == 0) {
        return run_call(arguments[2]);
    }
    fprintf(stderr, "usage: weivel-benchmark-cross-process measure | gate <budget-file> | call <endpoint> | serve-probe <endpoint>\n");
    return EXIT_UNUSABLE;
}
