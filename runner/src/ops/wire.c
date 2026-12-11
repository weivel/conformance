#include "adapters.h"
#include "wire_values.h"

#include <stdlib.h>
#include <string.h>

/**
 * The table and the handles of the vector being answered, made afresh for each, the runner answering one at a time.
 */
static wire_crossings crossings;
static weivel_standard_wire_handles crossing_handles;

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
                                                       &crossing_handles, NULL, &buffer, &refusal);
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
                                         &crossing_handles, NULL, storages, NULL);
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
    if (!wire_call_build(owner, description, &sent, part, value, &crossings)) {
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

/** Answers what an accepted decode wrote by encoding it again: `bytes`, null when that encode refuses it. */
static int answer_arrived(arena *owner, const weivel_standard_description *description,
                          const weivel_standard_wire_contract *contract, size_t operation,
                          weivel_standard_wire_part part, const wire_call *arrived, void **storages,
                          answer_writer *answer) {
    char *again = NULL;
    char *refused_at = NULL;
    weivel_status status = encode_part(owner, contract, operation, part, arrived, &again, &refused_at);
    wire_call_release_arrived(description, arrived, storages);
    free(refused_at);
    if (status == WEIVEL_STATUS_OUT_OF_MEMORY) {
        return 0;
    }
    answer_begin_object(answer);
    answer_key(answer, "bytes");
    if (again == NULL) {
        answer_null(answer);
    } else {
        answer_string(answer, again);
    }
    answer_key(answer, "refused");
    answer_bool(answer, 0);
    answer_key(answer, "path");
    answer_null(answer);
    answer_end_object(answer);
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
                                         &crossing_handles, NULL, storages, &refusal);
    if (status == WEIVEL_STATUS_OK) {
        answered = answer_arrived(owner, description, contract, operation, part, &arrived, storages, answer);
    } else if (status == WEIVEL_STATUS_MALFORMED && refusal.path != NULL) {
        answer_refusal(answer, 1, refusal.path);
    } else {
        answered = 0;
    }
    weivel_standard_refusal_release(&refusal);
    return answered;
}

/* The staged form a binding's values cross the engine in, paired with the wire's bytes. */

/** The contracts a staged DESCRIPTION reference names, the reference being the position in this list plus one. */
static const char *const STAGED_CONTRACTS[] = {"probe",           "takes_definition",    "answers_definition",
                                               "carries_definition", "carries_description", "ninefold"};

#define STAGED_CONTRACT_COUNT (sizeof STAGED_CONTRACTS / sizeof STAGED_CONTRACTS[0])

static int same_contract(const weivel_standard_description *one, const weivel_standard_description *other) {
    uint8_t first[WEIVEL_STANDARD_WIRE_FINGERPRINT_BYTES];
    uint8_t second[WEIVEL_STANDARD_WIRE_FINGERPRINT_BYTES];
    return one == other || (weivel_standard_wire_fingerprint(one, first, NULL) == WEIVEL_STATUS_OK &&
                            weivel_standard_wire_fingerprint(other, second, NULL) == WEIVEL_STATUS_OK &&
                            memcmp(first, second, sizeof first) == 0);
}

static weivel_status identify_staged_description(void *context, const weivel_standard_description *description,
                                                 uint64_t *reference) {
    size_t at;
    (void)context;
    for (at = 0; at < STAGED_CONTRACT_COUNT; at++) {
        if (same_contract(description, wire_contract_named(STAGED_CONTRACTS[at]))) {
            *reference = at + 1;
            return WEIVEL_STATUS_OK;
        }
    }
    return WEIVEL_STATUS_REFUSED;
}

static weivel_status find_staged_description(void *context, uint64_t reference,
                                             const weivel_standard_description **description) {
    (void)context;
    if (reference == 0 || reference > STAGED_CONTRACT_COUNT) {
        return WEIVEL_STATUS_REFUSED;
    }
    *description = wire_contract_named(STAGED_CONTRACTS[reference - 1]);
    return WEIVEL_STATUS_OK;
}

/** A handle and a definition are staged under the id they cross with, so one table serves both forms. */
static weivel_standard_wire_staged_references staged_references(void) {
    weivel_standard_wire_staged_references references;
    memset(&references, 0, sizeof references);
    references.size = (uint32_t)sizeof references;
    references.handles = &crossing_handles;
    references.identify_description = identify_staged_description;
    references.find_description = find_staged_description;
    return references;
}

static void answer_hex_or_null(answer_writer *answer, const char *key, const char *hex) {
    answer_key(answer, key);
    if (hex == NULL) {
        answer_null(answer);
    } else {
        answer_string(answer, hex);
    }
}

/** The hex of a converted part, or NULL when the conversion refused it; 0 when it could not be answered at all. */
static int converted(arena *owner, weivel_status status, const weivel_standard_wire_buffer *buffer, const char **hex) {
    *hex = NULL;
    if (status == WEIVEL_STATUS_MALFORMED) {
        return 1;
    }
    if (status != WEIVEL_STATUS_OK) {
        return 0;
    }
    *hex = buffer->length == 0 ? "" : wire_hex_of(owner, buffer->bytes, buffer->length);
    return *hex != NULL;
}

/**
 * Stages `bytes` and unstages `staged`, each direction from a fresh table, since a stage frees the definitions and
 * descriptions it decoded before it answers.
 */
static int answer_stage(arena *owner, const weivel_standard_wire_contract *contract, size_t operation,
                        weivel_standard_wire_part part, const weivel_json_value *given, answer_writer *answer) {
    weivel_standard_wire_staged_references references = staged_references();
    weivel_standard_refusal refusal = WEIVEL_INIT(weivel_standard_refusal);
    weivel_standard_wire_buffer staged = WEIVEL_INIT(weivel_standard_wire_buffer);
    weivel_standard_wire_buffer wire = WEIVEL_INIT(weivel_standard_wire_buffer);
    uint8_t *bytes = NULL;
    uint8_t *staged_bytes = NULL;
    size_t length = 0;
    size_t staged_length = 0;
    const char *staged_hex = NULL;
    const char *wire_hex = NULL;
    int answered = wire_bytes_of_hex(owner, text_given(given, "bytes"), &bytes, &length) &&
                   wire_bytes_of_hex(owner, text_given(given, "staged"), &staged_bytes, &staged_length);
    answered = answered && converted(owner,
                                     weivel_standard_wire_stage(contract, operation, part, bytes, length,
                                                                &crossing_handles, &references, NULL, &staged,
                                                                &refusal),
                                     &staged, &staged_hex);
    wire_crossings_begin(&crossings, owner);
    answered = answered && converted(owner,
                                     weivel_standard_wire_unstage(contract, operation, part, staged_bytes,
                                                                  staged_length, &references, &crossing_handles, NULL,
                                                                  &wire, refusal.path == NULL ? &refusal : NULL),
                                     &wire, &wire_hex);
    if (answered) {
        answer_begin_object(answer);
        answer_hex_or_null(answer, "staged", staged_hex);
        answer_hex_or_null(answer, "bytes", wire_hex);
        answer_key(answer, "refused");
        answer_bool(answer, refusal.path != NULL);
        answer_hex_or_null(answer, "path", refusal.path);
        answer_end_object(answer);
    }
    weivel_standard_wire_buffer_release(&staged);
    weivel_standard_wire_buffer_release(&wire);
    weivel_standard_refusal_release(&refusal);
    return answered;
}

static int answer_call(arena *owner, const weivel_standard_description *description,
                       const weivel_standard_wire_contract *contract, const weivel_json_value *given,
                       answer_writer *answer) {
    size_t operation = wire_operation_named(description, text_given(given, "operation"));
    const weivel_json_value *value = weivel_json_object_get(given, "value");
    weivel_standard_wire_part part;
    if (operation == SIZE_MAX || !part_named(text_given(given, "part"), &part)) {
        return 0;
    }
    if (value != NULL) {
        return answer_encode(owner, description, contract, operation, part, value, answer);
    }
    if (weivel_json_object_get(given, "staged") != NULL) {
        return answer_stage(owner, contract, operation, part, given, answer);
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

static int answer_fingerprint(const weivel_standard_description *description, answer_writer *answer) {
    uint8_t fingerprint[WEIVEL_STANDARD_WIRE_FINGERPRINT_BYTES];
    arena owner;
    char *hex;
    if (weivel_standard_wire_fingerprint(description, fingerprint, NULL) != WEIVEL_STATUS_OK) {
        return 0;
    }
    arena_init(&owner);
    hex = wire_hex_of(&owner, fingerprint, sizeof fingerprint);
    if (hex != NULL) {
        answer_begin_object(answer);
        answer_key(answer, "fingerprint");
        answer_string(answer, hex);
        answer_end_object(answer);
    }
    arena_release(&owner);
    return hex != NULL;
}

/**
 * Seeds the table with what `table` says this side handed across earlier: each entry `{ receivers, contract }` a
 * definition of this side's under the id `receivers`, described by the contract named. Returns 0 for any other entry.
 */
static int seed_table(const weivel_json_value *table) {
    size_t at;
    uint64_t id;
    if (table == NULL) {
        return 1;
    }
    if (weivel_json_kind_of(table) != WEIVEL_JSON_ARRAY) {
        return 0;
    }
    for (at = 0; at < weivel_json_array_length(table); at++) {
        const weivel_json_value *entry = weivel_json_array_at(table, at);
        const weivel_json_value *receivers = weivel_json_object_get(entry, "receivers");
        const weivel_standard_description *description = wire_contract_named(text_given(entry, "contract"));
        int64_t whole = 0;
        if (weivel_json_kind_of(entry) != WEIVEL_JSON_OBJECT || weivel_json_object_size(entry) != 2 ||
            description == NULL || receivers == NULL || !weivel_json_as_int64(receivers, &whole) || whole <= 0) {
            return 0;
        }
        id = (uint64_t)whole;
        if (!wire_crossings_record(&crossings, id, description)) {
            return 0;
        }
    }
    return 1;
}

typedef enum { WIRE_ENCODE, WIRE_DECODE, WIRE_STAGE, WIRE_CONTRACT, WIRE_FINGERPRINT } wire_question;

/** The keys a `given` may hold for its question; any other key, or `value` beside `bytes`, makes it no question. */
static int holds_only(const weivel_json_value *given, wire_question question) {
    static const char *const KEYS[] = {"contract", "operation", "part",       "value",
                                       "bytes",    "table",     "fingerprint", "staged"};
    int calls = question == WIRE_ENCODE || question == WIRE_DECODE || question == WIRE_STAGE;
    size_t key;
    for (key = 0; key < weivel_json_object_size(given); key++) {
        const char *name = weivel_json_object_key_at(given, key);
        int allowed = strcmp(name, KEYS[0]) == 0;
        allowed = allowed || (calls && (strcmp(name, KEYS[1]) == 0 || strcmp(name, KEYS[2]) == 0 ||
                                        strcmp(name, KEYS[5]) == 0));
        allowed = allowed || (question == WIRE_FINGERPRINT && strcmp(name, KEYS[6]) == 0);
        allowed = allowed || (question == WIRE_ENCODE && strcmp(name, KEYS[3]) == 0);
        allowed = allowed || ((question == WIRE_DECODE || question == WIRE_STAGE) && strcmp(name, KEYS[4]) == 0);
        allowed = allowed || (question == WIRE_STAGE && strcmp(name, KEYS[7]) == 0);
        if (!allowed) {
            return 0;
        }
    }
    return 1;
}

static int asks_a_fingerprint(const weivel_json_value *given) {
    int asked = 0;
    return weivel_json_as_bool(weivel_json_object_get(given, "fingerprint"), &asked) && asked;
}

/**
 * The question `given` asks: an encode with `value`, a decode with `bytes`, and a contract question with the contract
 * alone, so a call naming an operation and a part but neither of the two is no question at all.
 */
static int question_of(const weivel_json_value *given, wire_question *question) {
    int names_call = weivel_json_object_get(given, "operation") != NULL || weivel_json_object_get(given, "part") != NULL;
    if (weivel_json_object_get(given, "value") != NULL) {
        *question = WIRE_ENCODE;
    } else if (weivel_json_object_get(given, "staged") != NULL) {
        *question = WIRE_STAGE;
        return weivel_json_object_get(given, "bytes") != NULL && names_call &&
               weivel_json_kind_of(given) == WEIVEL_JSON_OBJECT && holds_only(given, *question);
    } else if (weivel_json_object_get(given, "bytes") != NULL) {
        *question = WIRE_DECODE;
    } else if (asks_a_fingerprint(given)) {
        *question = WIRE_FINGERPRINT;
    } else if (!names_call) {
        *question = WIRE_CONTRACT;
    } else {
        return 0;
    }
    return weivel_json_kind_of(given) == WEIVEL_JSON_OBJECT && holds_only(given, *question);
}

int adapter_wire(const weivel_json_value *given, answer_writer *answer) {
    const weivel_standard_description *description = wire_contract_named(text_given(given, "contract"));
    weivel_standard_wire_contract *contract = NULL;
    arena owner;
    int answered;
    wire_question question;
    if (description == NULL || !question_of(given, &question)) {
        return 0;
    }
    if (question == WIRE_CONTRACT) {
        return answer_contract(description, answer);
    }
    if (question == WIRE_FINGERPRINT) {
        return answer_fingerprint(description, answer);
    }
    if (weivel_standard_wire_contract_make(description, &contract, NULL) != WEIVEL_STATUS_OK) {
        return 0;
    }
    arena_init(&owner);
    wire_crossings_begin(&crossings, &owner);
    crossing_handles = wire_handles_of(&crossings);
    answered = seed_table(weivel_json_object_get(given, "table")) &&
               answer_call(&owner, description, contract, given, answer);
    arena_release(&owner);
    weivel_standard_wire_contract_release(contract);
    return answered;
}
