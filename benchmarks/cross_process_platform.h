#ifndef CONFORMANCE_BENCHMARKS_CROSS_PROCESS_PLATFORM_H
#define CONFORMANCE_BENCHMARKS_CROSS_PROCESS_PLATFORM_H

#include <stddef.h>
#include <stdint.h>

#define SERVER_ENDPOINT_CAPACITY 512
#define SERVER_DIRECTORY_CAPACITY (SERVER_ENDPOINT_CAPACITY - 8)
#define SERVER_SECRET_BYTES 32

/** The environment variable a Windows server reads its session's secret from, as hex. */
#define SERVER_SECRET_VARIABLE "WEIVEL_BENCHMARK_CROSS_PROCESS_SECRET"

/** The name of the system this build runs on, as a budget line writes it: `linux`, `windows` or `macos`. */
const char *platform_name(void);

/** Serves one connection at `endpoint` until the other side closes it; 1 when it ended that way. */
typedef int (*server_serve)(const char *endpoint, const uint8_t *secret);

/**
 * The serving child process and the place it listens at: a socket in a fresh directory only this user may enter, or
 * a pipe named at random on Windows.
 */
typedef struct {
    char endpoint[SERVER_ENDPOINT_CAPACITY];
    char directory[SERVER_DIRECTORY_CAPACITY];
    uint8_t secret[SERVER_SECRET_BYTES];
    intptr_t process;
    int started;
    int exited;
    int exit_code;
} server_process;

/** Picks the endpoint and a fresh secret from the system's random source; 1 on success. */
int server_prepare(server_process *server);

/**
 * Starts the server at the prepared endpoint: on Windows this program run again as `<mode> <endpoint>`, the secret in
 * SERVER_SECRET_VARIABLE, elsewhere a fork that calls `serve` itself. 1 when it started.
 */
int server_start(server_process *server, const char *mode, server_serve serve);

/** 1 while the server has not exited. */
int server_is_running(server_process *server);

/**
 * Waits up to `milliseconds` for the server to exit, then ends it, and removes the endpoint's directory; 1 when it
 * exited by itself with code 0.
 */
int server_finish(server_process *server, unsigned milliseconds);

/** Reads the secret a Windows server was handed; 1 on success. */
int server_secret_from_environment(uint8_t *secret);

void platform_pause(unsigned milliseconds);

/** Calls `expire` on a thread of its own once `milliseconds` pass, unless stopped first. */
typedef struct platform_watchdog platform_watchdog;

/** Starts a watchdog; NULL when no thread could be started. */
platform_watchdog *platform_watchdog_start(unsigned milliseconds, void (*expire)(void *context), void *context);

/** Stops the watchdog and waits for its thread, so `expire` has returned or will never run; a no-op for NULL. */
void platform_watchdog_stop(platform_watchdog *watchdog);

/** A monotonic clock in nanoseconds; 0 when the platform answers none. */
double platform_now_nanoseconds(void);

/** Fills `bytes` from the system's secure random source; 1 on success. */
int platform_random(uint8_t *bytes, size_t length);

typedef struct platform_lock platform_lock;

/** NULL when the system gave none. */
platform_lock *platform_lock_create(void);
void platform_lock_acquire(platform_lock *lock);
void platform_lock_release(platform_lock *lock);
/** A no-op for NULL. */
void platform_lock_destroy(platform_lock *lock);

typedef struct platform_thread platform_thread;

/** Runs `run(argument)` on a thread of its own; NULL when the system gave none. */
platform_thread *platform_thread_start(void (*run)(void *argument), void *argument);

/** Waits for the thread to return and frees it; a no-op for NULL. */
void platform_thread_join(platform_thread *thread);

/** Shut until opened once, after which every wait returns at once. */
typedef struct platform_gate platform_gate;

/** NULL when the system gave none. */
platform_gate *platform_gate_create(void);
void platform_gate_wait(platform_gate *gate);
void platform_gate_open(platform_gate *gate);
/** A no-op for NULL. */
void platform_gate_destroy(platform_gate *gate);

#endif
