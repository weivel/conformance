#include "adapters.h"
#include "wire_values.h"

#include <probe.h>
#include <refused.h>

#include <stdlib.h>
#include <string.h>

/**
 * The contracts of the standard's `weivel_standard_wire_probe`, by the name a vector gives.
 * @implNote Called by name rather than through a table, since the address of an imported function is no constant to
 * MSVC.
 */
static const weivel_standard_description *contract_named(const char *name) {
    if (name == NULL) {
        return NULL;
    }
    if (strcmp(name, "probe") == 0) {
        return wire_probe_description();
    }
    if (strcmp(name, "takes_definition") == 0) {
        return wire_takes_definition_description();
    }
    if (strcmp(name, "answers_definition") == 0) {
        return wire_answers_definition_description();
    }
    if (strcmp(name, "carries_definition") == 0) {
        return wire_carries_definition_description();
    }
    return strcmp(name, "carries_description") == 0 ? wire_carries_description_description() : NULL;
}

static int part_named(const char *name, weivel_standard_wire_part *part) {
    static const struct {
        const char *name;
        weivel_standard_wire_part part;
    } PARTS[] = {
        {"inputs", WEIVEL_STANDARD_WIRE_INPUTS},
        {"answers", WEIVEL_STANDARD_WIRE_ANSWERS},
        {"refusal", WEIVEL_STANDARD_WIRE_REFUSAL},
    };
    size_t at;
    for (at = 0; name != NULL && at < sizeof PARTS / sizeof PARTS[0]; at++) {
        if (strcmp(PARTS[at].name, name) == 0) {
            *part = PARTS[at].part;
            return 1;
        }
    }
    return 0;
}

static const char *text_given(const weivel_json_value *given, const char *key) {
    return weivel_json_as_string(weivel_json_object_get(given, key));
}

static void answer_refusal(answer_writer *answer, int refused, const char *path) {
    answer_begin_object(answer);
    answer_key(answer, "refused");
    answer_bool(answer, refused);
    answer_key(answer, "path");
    if (refused) {
        answer_string(answer, path);
    } else {
        answer_null(answer);
    }
    answer_end_object(answer);
}

/** Encodes the call's part; `*hex` its bytes on OK, `*refused_at` the refusal's path, to be freed, on MALFORMED. */
static weivel_status encode_part(arena *owner, const weivel_standard_wire_contract *contract, size_t operation,
                                 weivel_standard_wire_part part, const wire_call *call, char **hex,
                                 char **refused_at) {
    weivel_standard_wire_buffer buffer = WEIVEL_INIT(weivel_standard_wire_buffer);
    weivel_standard_refusal refusal = WEIVEL_INIT(weivel_standard_refusal);
    weivel_status status = weivel_standard_wire_encode(contract, operation, part, call->arguments,
                                                       &WIRE_HANDLES_AS_ADDRESSES, NULL, &buffer, &refusal);
    *hex = NULL;
    *refused_at = NULL;
    if (status == WEIVEL_STATUS_OK) {
        *hex = wire_hex_of(owner, buffer.bytes, buffer.length);
    } else if (status == WEIVEL_STATUS_MALFORMED && refusal.path != NULL) {
        *refused_at = text_duplicate(refusal.path);
    }
    weivel_standard_wire_buffer_release(&buffer);
    weivel_standard_refusal_release(&refusal);
    return *hex == NULL && *refused_at == NULL ? WEIVEL_STATUS_OUT_OF_MEMORY : status;
}

/** Decodes `hex` into a fresh call and encodes what arrived; `*again` its bytes, NULL when the decode refused them. */
static int encode_again(arena *owner, const weivel_standard_description *description,
                        const weivel_standard_wire_contract *contract, size_t operation, weivel_standard_wire_part part,
                        const char *hex, char **again) {
    void *storages[WIRE_MOST_PARAMETERS] = {0};
    wire_call arrived;
    uint8_t *bytes = NULL;
    size_t length = 0;
    char *refused_at = NULL;
    weivel_status status;
    *again = NULL;
    if (!wire_bytes_of_hex(owner, hex, &bytes, &length) ||
        !wire_call_prepare(owner, description, operation, &arrived)) {
        return 0;
    }
    status = weivel_standard_wire_decode(contract, operation, part, bytes, length, arrived.arguments,
                                         &WIRE_HANDLES_AS_ADDRESSES, NULL, storages, NULL);
    if (status == WEIVEL_STATUS_MALFORMED) {
        return 1;
    }
    if (status != WEIVEL_STATUS_OK) {
        return 0;
    }
    status = encode_part(owner, contract, operation, part, &arrived, again, &refused_at);
    wire_call_release_arrived(description, &arrived, storages);
    free(refused_at);
    return status != WEIVEL_STATUS_OUT_OF_MEMORY;
}

static void answer_encoded(answer_writer *answer, const char *hex, const char *again) {
    int stable = again != NULL && strcmp(hex, again) == 0;
    answer_begin_object(answer);
    answer_key(answer, "bytes");
    if (stable) {
        answer_string(answer, hex);
    } else {
        answer_null(answer);
        answer_key(answer, "again");
        if (again == NULL) {
            answer_null(answer);
        } else {
            answer_string(answer, again);
        }
    }
    answer_key(answer, "refused");
    answer_bool(answer, 0);
    answer_key(answer, "path");
    answer_null(answer);
    answer_end_object(answer);
}

static int answer_encode(arena *owner, const weivel_standard_description *description,
                         const weivel_standard_wire_contract *contract, size_t operation,
                         weivel_standard_wire_part part, const weivel_json_value *value, answer_writer *answer) {
    wire_call sent;
    char *hex = NULL;
    char *again = NULL;
    char *refused_at = NULL;
    weivel_status status;
    if (!wire_call_prepare(owner, description, operation, &sent)) {
        return 0;
    }
    wire_call_build(owner, description, &sent, part, value);
    if (owner->failed) {
        return 0;
    }
    status = encode_part(owner, contract, operation, part, &sent, &hex, &refused_at);
    if (status == WEIVEL_STATUS_MALFORMED) {
        answer_refusal(answer, 1, refused_at);
        free(refused_at);
        return 1;
    }
    if (status != WEIVEL_STATUS_OK || !encode_again(owner, description, contract, operation, part, hex, &again)) {
        return 0;
    }
    answer_encoded(answer, hex, again);
    return 1;
}

static int answer_decode(arena *owner, const weivel_standard_description *description,
                         const weivel_standard_wire_contract *contract, size_t operation,
                         weivel_standard_wire_part part, const char *hex, answer_writer *answer) {
    void *storages[WIRE_MOST_PARAMETERS] = {0};
    weivel_standard_refusal refusal = WEIVEL_INIT(weivel_standard_refusal);
    wire_call arrived;
    uint8_t *bytes = NULL;
    size_t length = 0;
    weivel_status status;
    int answered = 1;
    if (hex == NULL || !wire_bytes_of_hex(owner, hex, &bytes, &length) ||
        !wire_call_prepare(owner, description, operation, &arrived)) {
        return 0;
    }
    status = weivel_standard_wire_decode(contract, operation, part, bytes, length, arrived.arguments,
                                         &WIRE_HANDLES_AS_ADDRESSES, NULL, storages, &refusal);
    if (status == WEIVEL_STATUS_OK) {
        wire_call_release_arrived(description, &arrived, storages);
        answer_refusal(answer, 0, NULL);
    } else if (status == WEIVEL_STATUS_MALFORMED && refusal.path != NULL) {
        answer_refusal(answer, 1, refusal.path);
    } else {
        answered = 0;
    }
    weivel_standard_refusal_release(&refusal);
    return answered;
}

static int answer_call(arena *owner, const weivel_standard_description *description,
                       const weivel_standard_wire_contract *contract, const weivel_json_value *given,
                       answer_writer *answer) {
    size_t operation = wire_operation_named(description, text_given(given, "operation"));
    weivel_standard_wire_part part;
    if (operation == SIZE_MAX || !part_named(text_given(given, "part"), &part)) {
        return 0;
    }
    if (weivel_json_object_get(given, "value") != NULL) {
        return answer_encode(owner, description, contract, operation, part, weivel_json_object_get(given, "value"),
                             answer);
    }
    return answer_decode(owner, description, contract, operation, part, text_given(given, "bytes"), answer);
}

static int answer_contract(const weivel_standard_description *description, answer_writer *answer) {
    weivel_standard_wire_contract *contract = NULL;
    weivel_standard_refusal refusal = WEIVEL_INIT(weivel_standard_refusal);
    weivel_status status = weivel_standard_wire_contract_make(description, &contract, &refusal);
    int answered = status == WEIVEL_STATUS_OK || (status == WEIVEL_STATUS_REFUSED && refusal.path != NULL);
    if (answered) {
        answer_refusal(answer, status == WEIVEL_STATUS_REFUSED, refusal.path);
    }
    weivel_standard_wire_contract_release(contract);
    weivel_standard_refusal_release(&refusal);
    return answered;
}

static int is_call(const weivel_json_value *given) {
    return weivel_json_object_get(given, "value") != NULL || weivel_json_object_get(given, "bytes") != NULL;
}

int adapter_wire(const weivel_json_value *given, answer_writer *answer) {
    const weivel_standard_description *description = contract_named(text_given(given, "contract"));
    weivel_standard_wire_contract *contract = NULL;
    arena owner;
    int answered;
    if (description == NULL) {
        return 0;
    }
    if (!is_call(given)) {
        return answer_contract(description, answer);
    }
    if (weivel_standard_wire_contract_make(description, &contract, NULL) != WEIVEL_STATUS_OK) {
        return 0;
    }
    arena_init(&owner);
    answered = answer_call(&owner, description, contract, given, answer);
    arena_release(&owner);
    weivel_standard_wire_contract_release(contract);
    return answered;
}
