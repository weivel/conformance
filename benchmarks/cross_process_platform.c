#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#if defined(__APPLE__)
/** Apple's headers hide mkdtemp under a strict _POSIX_C_SOURCE otherwise. */
#define _DARWIN_C_SOURCE
#endif

#include "cross_process_platform.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#include <wchar.h>
#else
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#endif

#define ENDPOINT_NAME_BYTES 16
#define SERVER_MODE_CAPACITY 32

const char *platform_name(void) {
#if defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}

static int hex_digit(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }
    return character >= 'a' && character <= 'f' ? character - 'a' + 10 : -1;
}

int server_secret_from_environment(uint8_t *secret) {
    const char *hex = getenv(SERVER_SECRET_VARIABLE);
    size_t at;
    if (hex == NULL || strlen(hex) != SERVER_SECRET_BYTES * 2) {
        return 0;
    }
    for (at = 0; at < SERVER_SECRET_BYTES; at++) {
        int high = hex_digit(hex[at * 2]);
        int low = hex_digit(hex[at * 2 + 1]);
        if (high < 0 || low < 0) {
            return 0;
        }
        secret[at] = (uint8_t)(high * 16 + low);
    }
    return 1;
}

#if defined(_WIN32)

static void write_hex(const uint8_t *bytes, size_t length, char *hex) {
    static const char DIGITS[] = "0123456789abcdef";
    size_t at;
    for (at = 0; at < length; at++) {
        hex[at * 2] = DIGITS[bytes[at] >> 4];
        hex[at * 2 + 1] = DIGITS[bytes[at] & 0x0f];
    }
    hex[length * 2] = '\0';
}

int platform_random(uint8_t *bytes, size_t length) {
    return BCryptGenRandom(NULL, bytes, (ULONG)length, BCRYPT_USE_SYSTEM_PREFERRED_RNG) >= 0;
}

int server_prepare(server_process *server) {
    uint8_t name[ENDPOINT_NAME_BYTES];
    char hex[ENDPOINT_NAME_BYTES * 2 + 1];
    memset(server, 0, sizeof *server);
    if (!platform_random(name, sizeof name) || !platform_random(server->secret, sizeof server->secret)) {
        return 0;
    }
    write_hex(name, sizeof name, hex);
    snprintf(server->endpoint, sizeof server->endpoint, "\\\\.\\pipe\\weivel-benchmark-%s", hex);
    return 1;
}

static int command_line(const server_process *server, const char *mode, wchar_t *program, wchar_t *command,
                        size_t capacity) {
    wchar_t endpoint[SERVER_ENDPOINT_CAPACITY];
    wchar_t wide_mode[SERVER_MODE_CAPACITY];
    DWORD length = GetModuleFileNameW(NULL, program, MAX_PATH);
    if (length == 0 || length == MAX_PATH ||
        MultiByteToWideChar(CP_UTF8, 0, server->endpoint, -1, endpoint, SERVER_ENDPOINT_CAPACITY) == 0 ||
        MultiByteToWideChar(CP_UTF8, 0, mode, -1, wide_mode, SERVER_MODE_CAPACITY) == 0) {
        return 0;
    }
    return swprintf(command, capacity, L"\"%ls\" %ls %ls", program, wide_mode, endpoint) > 0;
}

/** The secret crosses in the environment, which only this user's processes can read, and never on the command line. */
static int create_server(server_process *server, wchar_t *program, wchar_t *command) {
    char hex[SERVER_SECRET_BYTES * 2 + 1];
    STARTUPINFOW startup;
    PROCESS_INFORMATION information;
    BOOL created;
    memset(&startup, 0, sizeof startup);
    startup.cb = sizeof startup;
    write_hex(server->secret, sizeof server->secret, hex);
    if (!SetEnvironmentVariableA(SERVER_SECRET_VARIABLE, hex)) {
        return 0;
    }
    created = CreateProcessW(program, command, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &information);
    SetEnvironmentVariableA(SERVER_SECRET_VARIABLE, NULL);
    SecureZeroMemory(hex, sizeof hex);
    if (!created) {
        return 0;
    }
    CloseHandle(information.hThread);
    server->process = (intptr_t)information.hProcess;
    return 1;
}

int server_start(server_process *server, const char *mode, server_serve serve) {
    wchar_t program[MAX_PATH];
    wchar_t command[MAX_PATH + SERVER_MODE_CAPACITY + SERVER_ENDPOINT_CAPACITY + 16];
    (void)serve;
    server->started = command_line(server, mode, program, command, sizeof command / sizeof command[0]) &&
                      create_server(server, program, command);
    return server->started;
}

static void record_exit(server_process *server) {
    DWORD code = 0;
    GetExitCodeProcess((HANDLE)server->process, &code);
    server->exit_code = (int)code;
    server->exited = 1;
}

int server_is_running(server_process *server) {
    if (!server->started || server->exited) {
        return 0;
    }
    if (WaitForSingleObject((HANDLE)server->process, 0) == WAIT_TIMEOUT) {
        return 1;
    }
    record_exit(server);
    return 0;
}

int server_finish(server_process *server, unsigned milliseconds) {
    int clean;
    if (!server->started) {
        return 0;
    }
    if (!server->exited && WaitForSingleObject((HANDLE)server->process, milliseconds) == WAIT_TIMEOUT) {
        TerminateProcess((HANDLE)server->process, 3);
        WaitForSingleObject((HANDLE)server->process, INFINITE);
        record_exit(server);
        server->exit_code = -1;
    } else if (!server->exited) {
        record_exit(server);
    }
    clean = server->exit_code == 0;
    CloseHandle((HANDLE)server->process);
    server->started = 0;
    return clean;
}

void platform_pause(unsigned milliseconds) {
    Sleep(milliseconds);
}

double platform_now_nanoseconds(void) {
    LARGE_INTEGER frequency;
    LARGE_INTEGER counter;
    if (!QueryPerformanceFrequency(&frequency) || !QueryPerformanceCounter(&counter)) {
        return 0;
    }
    return (double)counter.QuadPart * 1e9 / (double)frequency.QuadPart;
}

struct platform_watchdog {
    HANDLE stopped;
    HANDLE thread;
    unsigned milliseconds;
    void (*expire)(void *context);
    void *context;
};

static DWORD WINAPI watch(LPVOID parameter) {
    platform_watchdog *watchdog = parameter;
    if (WaitForSingleObject(watchdog->stopped, watchdog->milliseconds) == WAIT_TIMEOUT) {
        watchdog->expire(watchdog->context);
    }
    return 0;
}

platform_watchdog *platform_watchdog_start(unsigned milliseconds, void (*expire)(void *context), void *context) {
    platform_watchdog *watchdog = calloc(1, sizeof *watchdog);
    if (watchdog == NULL) {
        return NULL;
    }
    watchdog->milliseconds = milliseconds;
    watchdog->expire = expire;
    watchdog->context = context;
    watchdog->stopped = CreateEventW(NULL, TRUE, FALSE, NULL);
    watchdog->thread = watchdog->stopped == NULL ? NULL : CreateThread(NULL, 0, watch, watchdog, 0, NULL);
    if (watchdog->thread == NULL) {
        if (watchdog->stopped != NULL) {
            CloseHandle(watchdog->stopped);
        }
        free(watchdog);
        return NULL;
    }
    return watchdog;
}

void platform_watchdog_stop(platform_watchdog *watchdog) {
    if (watchdog == NULL) {
        return;
    }
    SetEvent(watchdog->stopped);
    WaitForSingleObject(watchdog->thread, INFINITE);
    CloseHandle(watchdog->thread);
    CloseHandle(watchdog->stopped);
    free(watchdog);
}

struct platform_lock {
    CRITICAL_SECTION section;
};

platform_lock *platform_lock_create(void) {
    platform_lock *lock = calloc(1, sizeof *lock);
    if (lock != NULL) {
        InitializeCriticalSection(&lock->section);
    }
    return lock;
}

void platform_lock_acquire(platform_lock *lock) {
    EnterCriticalSection(&lock->section);
}

void platform_lock_release(platform_lock *lock) {
    LeaveCriticalSection(&lock->section);
}

void platform_lock_destroy(platform_lock *lock) {
    if (lock != NULL) {
        DeleteCriticalSection(&lock->section);
        free(lock);
    }
}

struct platform_thread {
    HANDLE handle;
    void (*run)(void *argument);
    void *argument;
};

static DWORD WINAPI run_thread(LPVOID parameter) {
    platform_thread *thread = parameter;
    thread->run(thread->argument);
    return 0;
}

platform_thread *platform_thread_start(void (*run)(void *argument), void *argument) {
    platform_thread *thread = calloc(1, sizeof *thread);
    if (thread == NULL) {
        return NULL;
    }
    thread->run = run;
    thread->argument = argument;
    thread->handle = CreateThread(NULL, 0, run_thread, thread, 0, NULL);
    if (thread->handle == NULL) {
        free(thread);
        return NULL;
    }
    return thread;
}

void platform_thread_join(platform_thread *thread) {
    if (thread != NULL) {
        WaitForSingleObject(thread->handle, INFINITE);
        CloseHandle(thread->handle);
        free(thread);
    }
}

struct platform_gate {
    HANDLE opened;
};

platform_gate *platform_gate_create(void) {
    platform_gate *gate = calloc(1, sizeof *gate);
    if (gate != NULL && (gate->opened = CreateEventW(NULL, TRUE, FALSE, NULL)) == NULL) {
        free(gate);
        gate = NULL;
    }
    return gate;
}

void platform_gate_wait(platform_gate *gate) {
    WaitForSingleObject(gate->opened, INFINITE);
}

void platform_gate_open(platform_gate *gate) {
    SetEvent(gate->opened);
}

void platform_gate_destroy(platform_gate *gate) {
    if (gate != NULL) {
        CloseHandle(gate->opened);
        free(gate);
    }
}

#else

int platform_random(uint8_t *bytes, size_t length) {
    FILE *source = fopen("/dev/urandom", "rb");
    size_t read = source == NULL ? 0 : fread(bytes, 1, length, source);
    if (source != NULL) {
        fclose(source);
    }
    return read == length;
}

int server_prepare(server_process *server) {
    const char *base = getenv("TMPDIR");
    memset(server, 0, sizeof *server);
    snprintf(server->directory, sizeof server->directory, "%s/weivel-benchmark-XXXXXX",
             base == NULL || base[0] == '\0' ? "/tmp" : base);
    if (!platform_random(server->secret, sizeof server->secret) || mkdtemp(server->directory) == NULL) {
        server->directory[0] = '\0';
        return 0;
    }
    snprintf(server->endpoint, sizeof server->endpoint, "%s/s", server->directory);
    return 1;
}

int server_start(server_process *server, const char *mode, server_serve serve) {
    pid_t child;
    (void)mode;
    fflush(NULL);
    child = fork();
    if (child == 0) {
        _exit(serve(server->endpoint, server->secret) ? 0 : 2);
    }
    server->started = child > 0;
    server->process = (intptr_t)child;
    return server->started;
}

static void record_exit(server_process *server, int status) {
    server->exit_code = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
    server->exited = 1;
}

int server_is_running(server_process *server) {
    int status = 0;
    if (!server->started || server->exited) {
        return 0;
    }
    if (waitpid((pid_t)server->process, &status, WNOHANG) == 0) {
        return 1;
    }
    record_exit(server, status);
    return 0;
}

int server_finish(server_process *server, unsigned milliseconds) {
    unsigned waited;
    int status = 0;
    for (waited = 0; server_is_running(server) && waited < milliseconds; waited += 10) {
        platform_pause(10);
    }
    if (server_is_running(server)) {
        kill((pid_t)server->process, SIGKILL);
        waitpid((pid_t)server->process, &status, 0);
        server->exited = 1;
        server->exit_code = -1;
    }
    if (server->directory[0] != '\0') {
        unlink(server->endpoint);
        rmdir(server->directory);
    }
    return server->started && server->exit_code == 0;
}

void platform_pause(unsigned milliseconds) {
    struct timespec pause;
    pause.tv_sec = (time_t)(milliseconds / 1000);
    pause.tv_nsec = (long)(milliseconds % 1000) * 1000000L;
    nanosleep(&pause, NULL);
}

double platform_now_nanoseconds(void) {
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) != 0) {
        return 0;
    }
    return (double)now.tv_sec * 1e9 + (double)now.tv_nsec;
}

struct platform_watchdog {
    pthread_mutex_t lock;
    pthread_cond_t woken;
    pthread_t thread;
    int stopped;
    struct timespec deadline;
    void (*expire)(void *context);
    void *context;
};

static void *watch(void *parameter) {
    platform_watchdog *watchdog = parameter;
    int waited = 0;
    int expired;
    pthread_mutex_lock(&watchdog->lock);
    while (!watchdog->stopped && waited != ETIMEDOUT) {
        waited = pthread_cond_timedwait(&watchdog->woken, &watchdog->lock, &watchdog->deadline);
    }
    expired = !watchdog->stopped;
    pthread_mutex_unlock(&watchdog->lock);
    if (expired) {
        watchdog->expire(watchdog->context);
    }
    return NULL;
}

static struct timespec deadline_after(unsigned milliseconds) {
    struct timespec deadline;
    clock_gettime(CLOCK_REALTIME, &deadline);
    deadline.tv_sec += (time_t)(milliseconds / 1000);
    deadline.tv_nsec += (long)(milliseconds % 1000) * 1000000L;
    if (deadline.tv_nsec >= 1000000000L) {
        deadline.tv_sec++;
        deadline.tv_nsec -= 1000000000L;
    }
    return deadline;
}

platform_watchdog *platform_watchdog_start(unsigned milliseconds, void (*expire)(void *context), void *context) {
    platform_watchdog *watchdog = calloc(1, sizeof *watchdog);
    if (watchdog == NULL) {
        return NULL;
    }
    watchdog->deadline = deadline_after(milliseconds);
    watchdog->expire = expire;
    watchdog->context = context;
    pthread_mutex_init(&watchdog->lock, NULL);
    pthread_cond_init(&watchdog->woken, NULL);
    if (pthread_create(&watchdog->thread, NULL, watch, watchdog) != 0) {
        pthread_cond_destroy(&watchdog->woken);
        pthread_mutex_destroy(&watchdog->lock);
        free(watchdog);
        return NULL;
    }
    return watchdog;
}

void platform_watchdog_stop(platform_watchdog *watchdog) {
    if (watchdog == NULL) {
        return;
    }
    pthread_mutex_lock(&watchdog->lock);
    watchdog->stopped = 1;
    pthread_cond_signal(&watchdog->woken);
    pthread_mutex_unlock(&watchdog->lock);
    pthread_join(watchdog->thread, NULL);
    pthread_cond_destroy(&watchdog->woken);
    pthread_mutex_destroy(&watchdog->lock);
    free(watchdog);
}

struct platform_lock {
    pthread_mutex_t mutex;
};

platform_lock *platform_lock_create(void) {
    platform_lock *lock = calloc(1, sizeof *lock);
    if (lock != NULL && pthread_mutex_init(&lock->mutex, NULL) != 0) {
        free(lock);
        lock = NULL;
    }
    return lock;
}

void platform_lock_acquire(platform_lock *lock) {
    pthread_mutex_lock(&lock->mutex);
}

void platform_lock_release(platform_lock *lock) {
    pthread_mutex_unlock(&lock->mutex);
}

void platform_lock_destroy(platform_lock *lock) {
    if (lock != NULL) {
        pthread_mutex_destroy(&lock->mutex);
        free(lock);
    }
}

struct platform_thread {
    pthread_t handle;
    void (*run)(void *argument);
    void *argument;
};

static void *run_thread(void *parameter) {
    platform_thread *thread = parameter;
    thread->run(thread->argument);
    return NULL;
}

platform_thread *platform_thread_start(void (*run)(void *argument), void *argument) {
    platform_thread *thread = calloc(1, sizeof *thread);
    if (thread == NULL) {
        return NULL;
    }
    thread->run = run;
    thread->argument = argument;
    if (pthread_create(&thread->handle, NULL, run_thread, thread) != 0) {
        free(thread);
        return NULL;
    }
    return thread;
}

void platform_thread_join(platform_thread *thread) {
    if (thread != NULL) {
        pthread_join(thread->handle, NULL);
        free(thread);
    }
}

struct platform_gate {
    pthread_mutex_t mutex;
    pthread_cond_t opened_signal;
    int opened;
};

platform_gate *platform_gate_create(void) {
    platform_gate *gate = calloc(1, sizeof *gate);
    if (gate == NULL) {
        return NULL;
    }
    if (pthread_mutex_init(&gate->mutex, NULL) != 0) {
        free(gate);
        return NULL;
    }
    if (pthread_cond_init(&gate->opened_signal, NULL) != 0) {
        pthread_mutex_destroy(&gate->mutex);
        free(gate);
        return NULL;
    }
    return gate;
}

void platform_gate_wait(platform_gate *gate) {
    pthread_mutex_lock(&gate->mutex);
    while (!gate->opened) {
        pthread_cond_wait(&gate->opened_signal, &gate->mutex);
    }
    pthread_mutex_unlock(&gate->mutex);
}

void platform_gate_open(platform_gate *gate) {
    pthread_mutex_lock(&gate->mutex);
    gate->opened = 1;
    pthread_cond_broadcast(&gate->opened_signal);
    pthread_mutex_unlock(&gate->mutex);
}

void platform_gate_destroy(platform_gate *gate) {
    if (gate != NULL) {
        pthread_cond_destroy(&gate->opened_signal);
        pthread_mutex_destroy(&gate->mutex);
        free(gate);
    }
}

#endif
