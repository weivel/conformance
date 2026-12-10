#ifndef CONFORMANCE_OPS_WIRE_VALUES_H
#define CONFORMANCE_OPS_WIRE_VALUES_H

#include "arena.h"

#include <weivel/description.h>
#include <weivel/json.h>
#include <weivel/value.h>
#include <weivel/wire.h>

#include <stddef.h>
#include <stdint.h>

#define WIRE_MOST_PARAMETERS 16

/** One parameter's variable as C passes it. */
typedef union {
    uint64_t word;
    double number;
    void *pointer;
} wire_slot;

/**
 * The arguments of one call of an operation, as weivel_standard_wire_encode and weivel_standard_wire_decode take them:
 * `arguments[at]` points at `slots[at]`, and an answer's slot points at the consumer's empty answer.
 */
typedef struct {
    const weivel_standard_described_operation *operation;
    wire_slot slots[WIRE_MOST_PARAMETERS];
    void *arguments[WIRE_MOST_PARAMETERS];
} wire_call;

/** The operation's index in the description, or SIZE_MAX for a name it does not hold. */
size_t wire_operation_named(const weivel_standard_description *description, const char *name);

/**
 * Readies a call of `operation`, each answer's slot pointing at an empty answer taken from `owner`. Returns 0 for an
 * operation of more parameters than a call holds, or when `owner` has failed.
 */
int wire_call_prepare(arena *owner, const weivel_standard_description *description, size_t operation,
                      wire_call *call);

/**
 * Builds `part` of the call from `value`, a JSON object by parameter name, walking the description: an integer kind as
 * a JSON integer or a decimal string within its width, an F64 as a number or {"bits": "<16 hex digits>"}, a TEXT as a
 * string or null, TEXTS as a list of them or null, BYTES as hex or null, a struct as an object by member name (an absent
 * member zero), a POINTER as null or its element, an ARRAY as a list or null, a VALUE as the JSON it is (NONE when
 * absent), and a HANDLE as its id or null, standing for the address equal to it. Returns 0 for anything else: a key
 * naming no parameter of the part or no member, a leading `size`, a STORAGE or a SIZE counting another, a fraction, a
 * number past its kind's width, an unparseable string, a wrong JSON kind, an answer the operation does not prepare, or
 * `owner` failing to take a block.
 */
int wire_call_build(arena *owner, const weivel_standard_description *description, wire_call *call,
                    weivel_standard_wire_part part, const weivel_json_value *value);

/** Frees what a decode answered into the call: its storages, and each answered struct's or tree's storage. */
void wire_call_release_arrived(const weivel_standard_description *description, const wire_call *call,
                               void **storages);

/**
 * Lowercase hex, whitespace allowed between bytes but never inside one, as bytes taken from `owner`; NULL with
 * `*length` 0 for none. Returns 0 for any other character, whitespace between a byte's two digits, or an odd count of
 * digits.
 */
int wire_bytes_of_hex(arena *owner, const char *hex, uint8_t **bytes, size_t *length);

/** The bytes as lowercase hex with nothing between them, taken from `owner`; NULL when it has failed. */
char *wire_hex_of(arena *owner, const uint8_t *bytes, size_t length);

/** Every handle crosses as the address it stands for, and an id arrives as the address equal to it. */
extern const weivel_standard_wire_handles WIRE_HANDLES_AS_ADDRESSES;

#endif
