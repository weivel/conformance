#include "wire_values.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** What a member or a parameter is, as far as building it needs. */
typedef struct {
    uint32_t kind;
    uint32_t element;
    const char *type;
} built_kind;

static void *take(arena *owner, size_t size) {
    return arena_take(owner, 1, size == 0 ? 1 : size);
}

size_t wire_operation_named(const weivel_standard_description *description, const char *name) {
    size_t at;
    for (at = 0; name != NULL && at < description->operation_count; at++) {
        if (strcmp(description->operations[at].name, name) == 0) {
            return at;
        }
    }
    return SIZE_MAX;
}

static const weivel_standard_described_type *type_named(const weivel_standard_description *description,
                                                        const char *name) {
    size_t at;
    for (at = 0; name != NULL && at < description->type_count; at++) {
        if (strcmp(description->types[at].name, name) == 0) {
            return &description->types[at];
        }
    }
    return NULL;
}

static int hex_digit(char character) {
    if (character >= '0' && character <= '9') {
        return character - '0';
    }
    if (character >= 'a' && character <= 'f') {
        return character - 'a' + 10;
    }
    return -1;
}

static int is_space(char character) {
    return character == ' ' || character == '\t' || character == '\n' || character == '\r';
}

int wire_bytes_of_hex(arena *owner, const char *hex, uint8_t **bytes, size_t *length) {
    uint8_t *taken = take(owner, strlen(hex) / 2 + 1);
    int high = -1;
    *bytes = NULL;
    *length = 0;
    for (; taken != NULL && *hex != '\0'; hex++) {
        int digit = hex_digit(*hex);
        if (digit < 0 && !is_space(*hex)) {
            return 0;
        }
        if (digit < 0) {
            continue;
        }
        if (high < 0) {
            high = digit;
        } else {
            taken[(*length)++] = (uint8_t)(high * 16 + digit);
            high = -1;
        }
    }
    *bytes = *length == 0 ? NULL : taken;
    return taken != NULL && high < 0;
}

char *wire_hex_of(arena *owner, const uint8_t *bytes, size_t length) {
    static const char DIGITS[] = "0123456789abcdef";
    char *hex = take(owner, length * 2 + 1);
    size_t at;
    for (at = 0; hex != NULL && at < length; at++) {
        hex[at * 2] = DIGITS[bytes[at] >> 4];
        hex[at * 2 + 1] = DIGITS[bytes[at] & 0x0f];
    }
    return hex;
}

static uint64_t unsigned_of(const weivel_json_value *json) {
    int64_t whole = 0;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_STRING) {
        return (uint64_t)strtoull(weivel_json_as_string(json), NULL, 10);
    }
    weivel_json_as_int64(json, &whole);
    return (uint64_t)whole;
}

static int64_t signed_of(const weivel_json_value *json) {
    int64_t whole = 0;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_STRING) {
        return (int64_t)strtoll(weivel_json_as_string(json), NULL, 10);
    }
    weivel_json_as_int64(json, &whole);
    return whole;
}

static double double_of(const weivel_json_value *json) {
    const weivel_json_value *bits = weivel_json_object_get(json, "bits");
    double number = 0;
    if (bits != NULL) {
        uint64_t raw = (uint64_t)strtoull(weivel_json_as_string(bits), NULL, 16);
        memcpy(&number, &raw, sizeof number);
        return number;
    }
    weivel_json_as_double(json, &number);
    return number;
}

static const char *text_of(arena *owner, const weivel_json_value *json) {
    const char *text = weivel_json_as_string(json);
    size_t length = weivel_json_string_length(json);
    char *copy;
    if (text == NULL) {
        return NULL;
    }
    copy = take(owner, length + 1);
    if (copy != NULL) {
        memcpy(copy, text, length);
    }
    return copy;
}

static void build_value(arena *owner, const weivel_json_value *json, weivel_standard_value *value);

static void build_list(arena *owner, const weivel_json_value *json, weivel_standard_value *value) {
    size_t count = weivel_json_array_length(json);
    weivel_standard_value *items = take(owner, count * sizeof *items);
    size_t at;
    for (at = 0; items != NULL && at < count; at++) {
        build_value(owner, weivel_json_array_at(json, at), &items[at]);
    }
    value->kind = WEIVEL_STANDARD_VALUE_LIST;
    value->items = count == 0 ? NULL : items;
    value->count = count;
}

static void build_record(arena *owner, const weivel_json_value *json, weivel_standard_value *value) {
    size_t count = weivel_json_object_size(json);
    weivel_standard_entry *entries = take(owner, count * sizeof *entries);
    size_t at;
    for (at = 0; entries != NULL && at < count; at++) {
        entries[at].key = weivel_json_object_key_at(json, at);
        entries[at].key_length = strlen(entries[at].key);
        build_value(owner, weivel_json_object_value_at(json, at), &entries[at].value);
    }
    value->kind = WEIVEL_STANDARD_VALUE_RECORD;
    value->entries = count == 0 ? NULL : entries;
    value->count = count;
}

static void build_value(arena *owner, const weivel_json_value *json, weivel_standard_value *value) {
    int boolean = 0;
    memset(value, 0, sizeof *value);
    switch (weivel_json_kind_of(json)) {
    case WEIVEL_JSON_NULL:
        value->kind = json == NULL ? WEIVEL_STANDARD_VALUE_NONE : WEIVEL_STANDARD_VALUE_NULL;
        return;
    case WEIVEL_JSON_BOOL:
        weivel_json_as_bool(json, &boolean);
        value->kind = WEIVEL_STANDARD_VALUE_BOOLEAN;
        value->boolean = (uint32_t)boolean;
        return;
    case WEIVEL_JSON_NUMBER:
        value->kind = WEIVEL_STANDARD_VALUE_NUMBER;
        weivel_json_as_double(json, &value->number);
        return;
    case WEIVEL_JSON_STRING:
        value->kind = WEIVEL_STANDARD_VALUE_TEXT;
        value->text = text_of(owner, json);
        value->length = weivel_json_string_length(json);
        return;
    case WEIVEL_JSON_ARRAY:
        build_list(owner, json, value);
        return;
    default:
        build_record(owner, json, value);
        return;
    }
}

static size_t element_size(const weivel_standard_description *description, const built_kind *kind) {
    const weivel_standard_described_type *type;
    switch (kind->element) {
    case WEIVEL_STANDARD_DESCRIBED_U32:
        return sizeof(uint32_t);
    case WEIVEL_STANDARD_DESCRIBED_SIZE:
        return sizeof(size_t);
    case WEIVEL_STANDARD_DESCRIBED_VALUE:
        return sizeof(weivel_standard_value);
    case WEIVEL_STANDARD_DESCRIBED_STRUCT:
        type = type_named(description, kind->type);
        return type == NULL ? 0 : type->size;
    default:
        return sizeof(uint64_t);
    }
}

static void build_struct(arena *owner, const weivel_standard_description *description,
                         const weivel_standard_described_type *type, const weivel_json_value *json, unsigned char *at);

static void build_scalar(uint32_t kind, const weivel_json_value *json, void *at) {
    uint32_t u32 = (uint32_t)unsigned_of(json);
    uint64_t u64 = unsigned_of(json);
    int64_t i64 = signed_of(json);
    double f64 = double_of(json);
    size_t size = (size_t)unsigned_of(json);
    switch (kind) {
    case WEIVEL_STANDARD_DESCRIBED_U32:
        memcpy(at, &u32, sizeof u32);
        return;
    case WEIVEL_STANDARD_DESCRIBED_U64:
        memcpy(at, &u64, sizeof u64);
        return;
    case WEIVEL_STANDARD_DESCRIBED_I64:
        memcpy(at, &i64, sizeof i64);
        return;
    case WEIVEL_STANDARD_DESCRIBED_F64:
        memcpy(at, &f64, sizeof f64);
        return;
    default:
        memcpy(at, &size, sizeof size);
        return;
    }
}

static void build_element(arena *owner, const weivel_standard_description *description, const built_kind *kind,
                          const weivel_json_value *json, unsigned char *at) {
    if (kind->element == WEIVEL_STANDARD_DESCRIBED_STRUCT) {
        build_struct(owner, description, type_named(description, kind->type), json, at);
    } else if (kind->element == WEIVEL_STANDARD_DESCRIBED_VALUE) {
        build_value(owner, json, (weivel_standard_value *)at);
    } else {
        build_scalar(kind->element, json, at);
    }
}

static const void *build_texts(arena *owner, const weivel_json_value *json, size_t count) {
    const char **texts = take(owner, count * sizeof *texts);
    size_t index;
    for (index = 0; texts != NULL && index < count; index++) {
        texts[index] = text_of(owner, weivel_json_array_at(json, index));
    }
    return count == 0 ? NULL : texts;
}

static const void *build_array(arena *owner, const weivel_standard_description *description, const built_kind *kind,
                               const weivel_json_value *json, size_t count) {
    size_t stride = element_size(description, kind);
    unsigned char *items = take(owner, count * stride);
    size_t index;
    for (index = 0; items != NULL && index < count; index++) {
        build_element(owner, description, kind, weivel_json_array_at(json, index), items + index * stride);
    }
    return count == 0 ? NULL : items;
}

static const void *build_pointed(arena *owner, const weivel_standard_description *description, const built_kind *kind,
                                 const weivel_json_value *json) {
    built_kind element = {kind->element, kind->element, kind->type};
    void *pointed;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_NULL) {
        return NULL;
    }
    pointed = take(owner, element_size(description, &element));
    if (pointed != NULL) {
        build_element(owner, description, &element, json, pointed);
    }
    return pointed;
}

/** Builds one member or input at `at`, as C holds it; a counted kind answers its count. */
static size_t build_slot(arena *owner, const weivel_standard_description *description, const built_kind *kind,
                         const weivel_json_value *json, void *at) {
    size_t count = weivel_json_kind_of(json) == WEIVEL_JSON_ARRAY ? weivel_json_array_length(json) : 0;
    uint8_t *bytes = NULL;
    const void *pointer = NULL;
    switch (kind->kind) {
    case WEIVEL_STANDARD_DESCRIBED_TEXT:
        pointer = text_of(owner, json);
        break;
    case WEIVEL_STANDARD_DESCRIBED_TEXTS:
        pointer = build_texts(owner, json, count);
        break;
    case WEIVEL_STANDARD_DESCRIBED_BYTES:
        if (!wire_bytes_of_hex(owner, weivel_json_as_string(json) == NULL ? "" : weivel_json_as_string(json), &bytes,
                               &count)) {
            owner->failed = 1;
        }
        pointer = bytes;
        break;
    case WEIVEL_STANDARD_DESCRIBED_ARRAY:
        pointer = build_array(owner, description, kind, json, count);
        break;
    case WEIVEL_STANDARD_DESCRIBED_POINTER:
        pointer = build_pointed(owner, description, kind, json);
        break;
    case WEIVEL_STANDARD_DESCRIBED_STRUCT:
        build_struct(owner, description, type_named(description, kind->type), json, at);
        return 0;
    case WEIVEL_STANDARD_DESCRIBED_VALUE:
        build_value(owner, json, at);
        return 0;
    case WEIVEL_STANDARD_DESCRIBED_HANDLE:
        pointer = (const void *)(uintptr_t)unsigned_of(json);
        break;
    default:
        build_scalar(kind->kind, json, at);
        return 0;
    }
    memcpy(at, &pointer, sizeof pointer);
    return count;
}

static void write_count(const weivel_standard_described_type *type, const char *counter, unsigned char *at,
                        size_t count) {
    size_t member;
    for (member = 0; counter != NULL && member < type->member_count; member++) {
        if (strcmp(type->members[member].name, counter) == 0) {
            memcpy(at + type->members[member].offset, &count, sizeof count);
        }
    }
}

static void build_struct(arena *owner, const weivel_standard_description *description,
                         const weivel_standard_described_type *type, const weivel_json_value *json, unsigned char *at) {
    size_t member;
    if (type == NULL || at == NULL) {
        owner->failed = 1;
        return;
    }
    for (member = 0; member < type->member_count; member++) {
        const weivel_standard_described_member *described = &type->members[member];
        built_kind kind = {described->kind, described->element, described->type};
        const weivel_json_value *given = weivel_json_object_get(json, described->name);
        if (member == 0 && strcmp(described->name, "size") == 0) {
            uint32_t size = (uint32_t)type->size;
            memcpy(at, &size, sizeof size);
            continue;
        }
        if (given == NULL && described->kind != WEIVEL_STANDARD_DESCRIBED_VALUE) {
            continue;
        }
        write_count(type, described->count, at,
                    build_slot(owner, description, &kind, given, at + described->offset));
    }
}

static int in_part(const weivel_standard_described_operation *operation, size_t at, weivel_standard_wire_part part) {
    const weivel_standard_described_parameter *parameter = &operation->parameters[at + 1];
    if (part == WEIVEL_STANDARD_WIRE_INPUTS) {
        return operation->returns == WEIVEL_STANDARD_DESCRIBED_NOTHING ||
               parameter->role == WEIVEL_STANDARD_DESCRIBED_INPUT;
    }
    if (part == WEIVEL_STANDARD_WIRE_ANSWERS) {
        return parameter->role == WEIVEL_STANDARD_DESCRIBED_ANSWER;
    }
    return parameter->role == WEIVEL_STANDARD_DESCRIBED_REFUSAL;
}

/** An empty answer for the consumer to receive into: a struct with its size, a tree, or a scalar's room. */
static void *empty_answer(arena *owner, const weivel_standard_description *description,
                          const weivel_standard_described_parameter *parameter) {
    const weivel_standard_described_type *type = type_named(description, parameter->type);
    void *answer;
    if (parameter->kind == WEIVEL_STANDARD_DESCRIBED_POINTER && type != NULL) {
        uint32_t size = (uint32_t)type->size;
        answer = take(owner, type->size);
        if (answer != NULL) {
            memcpy(answer, &size, sizeof size);
        }
        return answer;
    }
    if (parameter->kind == WEIVEL_STANDARD_DESCRIBED_VALUE) {
        weivel_standard_value_tree *tree = take(owner, sizeof *tree);
        if (tree != NULL) {
            tree->size = (uint32_t)sizeof *tree;
        }
        return tree;
    }
    return take(owner, sizeof(wire_slot));
}

int wire_call_prepare(arena *owner, const weivel_standard_description *description, size_t operation,
                      wire_call *call) {
    size_t at;
    memset(call, 0, sizeof *call);
    call->operation = &description->operations[operation];
    if (call->operation->parameter_count > WIRE_MOST_PARAMETERS + 1) {
        return 0;
    }
    for (at = 0; at + 1 < call->operation->parameter_count; at++) {
        const weivel_standard_described_parameter *parameter = &call->operation->parameters[at + 1];
        call->arguments[at] = &call->slots[at];
        if (parameter->role != WEIVEL_STANDARD_DESCRIBED_INPUT &&
            call->operation->returns == WEIVEL_STANDARD_DESCRIBED_STATUS) {
            call->slots[at].pointer = empty_answer(owner, description, parameter);
        }
    }
    return !owner->failed;
}

static size_t parameter_named(const weivel_standard_described_operation *operation, const char *name) {
    size_t at;
    for (at = 1; name != NULL && at < operation->parameter_count; at++) {
        if (strcmp(operation->parameters[at].name, name) == 0) {
            return at - 1;
        }
    }
    return SIZE_MAX;
}

static void build_input(arena *owner, const weivel_standard_description *description, wire_call *call, size_t at,
                        const weivel_json_value *given) {
    const weivel_standard_described_parameter *parameter = &call->operation->parameters[at + 1];
    built_kind kind = {parameter->kind, parameter->element, parameter->type};
    size_t counter = parameter_named(call->operation, parameter->count);
    size_t count = build_slot(owner, description, &kind, given, &call->slots[at]);
    if (counter != SIZE_MAX) {
        memcpy(&call->slots[counter], &count, sizeof count);
    }
}

static void build_answer(arena *owner, const weivel_standard_description *description, wire_call *call, size_t at,
                         const weivel_json_value *given) {
    const weivel_standard_described_parameter *parameter = &call->operation->parameters[at + 1];
    built_kind kind = {parameter->kind, parameter->element, parameter->type};
    if (parameter->kind == WEIVEL_STANDARD_DESCRIBED_POINTER) {
        build_struct(owner, description, type_named(description, parameter->type), given, call->slots[at].pointer);
    } else if (parameter->kind == WEIVEL_STANDARD_DESCRIBED_VALUE) {
        build_value(owner, given, &((weivel_standard_value_tree *)call->slots[at].pointer)->root);
    } else {
        build_slot(owner, description, &kind, given, call->slots[at].pointer);
    }
}

void wire_call_build(arena *owner, const weivel_standard_description *description, wire_call *call,
                     weivel_standard_wire_part part, const weivel_json_value *value) {
    size_t at;
    for (at = 0; !owner->failed && at + 1 < call->operation->parameter_count; at++) {
        const weivel_json_value *given = weivel_json_object_get(value, call->operation->parameters[at + 1].name);
        if (!in_part(call->operation, at, part) || given == NULL) {
            continue;
        }
        if (part == WEIVEL_STANDARD_WIRE_INPUTS) {
            build_input(owner, description, call, at, given);
        } else {
            build_answer(owner, description, call, at, given);
        }
    }
}

static void release_answered_storage(const weivel_standard_described_type *type, const void *answer) {
    size_t member;
    for (member = 0; type != NULL && member < type->member_count; member++) {
        if (type->members[member].kind == WEIVEL_STANDARD_DESCRIBED_STORAGE) {
            void *storage;
            memcpy(&storage, (const unsigned char *)answer + type->members[member].offset, sizeof storage);
            weivel_standard_wire_storage_release(storage);
        }
    }
}

void wire_call_release_arrived(const weivel_standard_description *description, const wire_call *call,
                               void **storages) {
    size_t at;
    for (at = 0; at + 1 < call->operation->parameter_count; at++) {
        const weivel_standard_described_parameter *parameter = &call->operation->parameters[at + 1];
        weivel_standard_wire_storage_release(storages[at]);
        if (parameter->role == WEIVEL_STANDARD_DESCRIBED_INPUT ||
            call->operation->returns != WEIVEL_STANDARD_DESCRIBED_STATUS) {
            continue;
        }
        if (parameter->kind == WEIVEL_STANDARD_DESCRIBED_VALUE) {
            weivel_standard_wire_storage_release(((weivel_standard_value_tree *)call->slots[at].pointer)->storage);
        }
        release_answered_storage(type_named(description, parameter->type), call->slots[at].pointer);
    }
}

static weivel_status identify_address(void *context, const char *type, void *handle, uint64_t *id) {
    (void)context;
    (void)type;
    *id = (uint64_t)(uintptr_t)handle;
    return WEIVEL_STATUS_OK;
}

static weivel_status find_address(void *context, const char *type, uint64_t id, void **handle) {
    (void)context;
    (void)type;
    *handle = (void *)(uintptr_t)id;
    return WEIVEL_STATUS_OK;
}

const weivel_standard_wire_handles WIRE_HANDLES_AS_ADDRESSES = {sizeof(weivel_standard_wire_handles), NULL,
                                                                identify_address, find_address};
