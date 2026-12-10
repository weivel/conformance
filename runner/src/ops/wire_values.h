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
#define WIRE_MOST_CROSSINGS 64

/** One definition a vector's call handed across or received, named as it was named first. */
typedef struct {
    const void *pointer;
    uint64_t id;
    /** A weivel_standard_wire_whose. */
    uint32_t whose;
    const weivel_standard_description *description;
} wire_crossing;

/**
 * The table of one vector, standing for both ends of one connection: a definition is named again exactly as it crossed
 * first, the sender's as the sender's and the receiver's own as the receiver's own, so decoding bytes and encoding what
 * arrived gives the same bytes; and a held answer is kept under the id it arrived with, or 1.
 */
typedef struct {
    arena *owner;
    wire_crossing items[WIRE_MOST_CROSSINGS];
    size_t count;
    uint64_t held[WIRE_MOST_PARAMETERS];
} wire_crossings;

void wire_crossings_begin(wire_crossings *crossings, arena *owner);

/**
 * Records that this side handed a definition across under `id` described by `description`, as a vector's `table`
 * says, so a receiver's own definition crossing under that id is found with that description. Returns 0 when the
 * table is full or `owner` failed.
 */
int wire_crossings_record(wire_crossings *crossings, uint64_t id, const weivel_standard_description *description);

/** Handles that cross a handle as its address and a definition and a held answer through `crossings`. */
weivel_standard_wire_handles wire_handles_of(wire_crossings *crossings);

/** The contract of the standard's test library a vector names, or NULL. */
const weivel_standard_description *wire_contract_named(const char *name);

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
 * absent), a HANDLE as its id or null, standing for the address equal to it, a DEFINITION or a DESCRIBED_DEFINITION
 * as null, `{ "senders": id, "offers": [operation names] }` or `{ "receivers": id }`, recorded in `crossings` (a
 * described definition beside a null description laid out by the probe's, so a vector can give one the encode must
 * refuse), and a DESCRIPTION as null or `{ "contract": name }`. Returns 0 for anything else: a key
 * naming no parameter of the part or no member, a leading `size`, a STORAGE or a SIZE counting another, a fraction, a
 * number past its kind's width, an unparseable string, a wrong JSON kind, an answer the operation does not prepare, or
 * `owner` failing to take a block.
 */
int wire_call_build(arena *owner, const weivel_standard_description *description, wire_call *call,
                    weivel_standard_wire_part part, const weivel_json_value *value, wire_crossings *crossings);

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


#endif
