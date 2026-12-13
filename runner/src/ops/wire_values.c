#include "wire_values.h"

#include <kinds.h>
#include <probe.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** What a member or a parameter is, as far as building it needs. */
typedef struct {
    uint32_t kind;
    uint32_t element;
    const char *type;
} built_kind;

#define F64_BITS_DIGITS 16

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
        if (digit < 0 && (!is_space(*hex) || high >= 0)) {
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

/** Decimal digits alone, at most `limit`; 0 for anything else, an empty text or an overflow. */
static int digits_within(const char *text, uint64_t limit, uint64_t *number) {
    uint64_t read = 0;
    if (*text == '\0') {
        return 0;
    }
    for (; *text != '\0'; text++) {
        uint64_t digit = (uint64_t)(*text - '0');
        if (*text < '0' || *text > '9' || read > (limit - digit) / 10) {
            return 0;
        }
        read = read * 10 + digit;
    }
    *number = read;
    return 1;
}

/** A whole number from a JSON integer or a decimal string, from 0 to `limit`. */
static int read_unsigned(const weivel_json_value *json, uint64_t limit, uint64_t *number) {
    int64_t whole = 0;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_STRING) {
        return digits_within(weivel_json_as_string(json), limit, number);
    }
    if (!weivel_json_as_int64(json, &whole) || whole < 0 || (uint64_t)whole > limit) {
        return 0;
    }
    *number = (uint64_t)whole;
    return 1;
}

static int read_signed(const weivel_json_value *json, int64_t *number) {
    const char *text = weivel_json_as_string(json);
    uint64_t magnitude = 0;
    if (weivel_json_kind_of(json) != WEIVEL_JSON_STRING) {
        return weivel_json_as_int64(json, number);
    }
    if (*text == '-') {
        if (!digits_within(text + 1, (uint64_t)INT64_MAX + 1, &magnitude)) {
            return 0;
        }
        *number = magnitude == (uint64_t)INT64_MAX + 1 ? INT64_MIN : -(int64_t)magnitude;
        return 1;
    }
    if (!digits_within(text, (uint64_t)INT64_MAX, &magnitude)) {
        return 0;
    }
    *number = (int64_t)magnitude;
    return 1;
}

/** `{"bits": "<16 lowercase hex digits>"}`, the object holding nothing else. */
static int read_double_bits(const weivel_json_value *json, double *number) {
    const char *bits = weivel_json_as_string(weivel_json_object_get(json, "bits"));
    uint64_t raw = 0;
    size_t at;
    if (weivel_json_object_size(json) != 1 || bits == NULL || strlen(bits) != F64_BITS_DIGITS) {
        return 0;
    }
    for (at = 0; at < F64_BITS_DIGITS; at++) {
        if (hex_digit(bits[at]) < 0) {
            return 0;
        }
        raw = raw * 16 + (uint64_t)hex_digit(bits[at]);
    }
    memcpy(number, &raw, sizeof *number);
    return 1;
}

static int read_double(const weivel_json_value *json, double *number) {
    if (weivel_json_kind_of(json) == WEIVEL_JSON_OBJECT) {
        return read_double_bits(json, number);
    }
    return weivel_json_as_double(json, number);
}

/** A TEXT: a string, copied, or null. */
static int read_text(arena *owner, const weivel_json_value *json, const char **text) {
    size_t length = weivel_json_string_length(json);
    char *copy;
    *text = NULL;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_NULL) {
        return 1;
    }
    if (weivel_json_kind_of(json) != WEIVEL_JSON_STRING || (copy = take(owner, length + 1)) == NULL) {
        return 0;
    }
    memcpy(copy, weivel_json_as_string(json), length);
    *text = copy;
    return 1;
}

static int build_value(arena *owner, const weivel_json_value *json, weivel_standard_value *value);

static int build_list(arena *owner, const weivel_json_value *json, weivel_standard_value *value) {
    size_t count = weivel_json_array_length(json);
    weivel_standard_value *items = take(owner, count * sizeof *items);
    size_t at;
    if (items == NULL) {
        return 0;
    }
    for (at = 0; at < count; at++) {
        if (!build_value(owner, weivel_json_array_at(json, at), &items[at])) {
            return 0;
        }
    }
    value->kind = WEIVEL_STANDARD_VALUE_LIST;
    value->items = count == 0 ? NULL : items;
    value->count = count;
    return 1;
}

static int build_record(arena *owner, const weivel_json_value *json, weivel_standard_value *value) {
    size_t count = weivel_json_object_size(json);
    weivel_standard_entry *entries = take(owner, count * sizeof *entries);
    size_t at;
    if (entries == NULL) {
        return 0;
    }
    for (at = 0; at < count; at++) {
        entries[at].key = weivel_json_object_key_at(json, at);
        entries[at].key_length = strlen(entries[at].key);
        if (!build_value(owner, weivel_json_object_value_at(json, at), &entries[at].value)) {
            return 0;
        }
    }
    value->kind = WEIVEL_STANDARD_VALUE_RECORD;
    value->entries = count == 0 ? NULL : entries;
    value->count = count;
    return 1;
}

/** A VALUE as the JSON it is; an absent one is NONE. */
static int build_value(arena *owner, const weivel_json_value *json, weivel_standard_value *value) {
    int boolean = 0;
    memset(value, 0, sizeof *value);
    switch (weivel_json_kind_of(json)) {
    case WEIVEL_JSON_NULL:
        value->kind = json == NULL ? WEIVEL_STANDARD_VALUE_NONE : WEIVEL_STANDARD_VALUE_NULL;
        return 1;
    case WEIVEL_JSON_BOOL:
        weivel_json_as_bool(json, &boolean);
        value->kind = WEIVEL_STANDARD_VALUE_BOOLEAN;
        value->boolean = (uint32_t)boolean;
        return 1;
    case WEIVEL_JSON_NUMBER:
        value->kind = WEIVEL_STANDARD_VALUE_NUMBER;
        return weivel_json_as_double(json, &value->number);
    case WEIVEL_JSON_STRING:
        value->kind = WEIVEL_STANDARD_VALUE_TEXT;
        value->length = weivel_json_string_length(json);
        return read_text(owner, json, &value->text);
    case WEIVEL_JSON_ARRAY:
        return build_list(owner, json, value);
    default:
        return build_record(owner, json, value);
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

static int build_struct(arena *owner, const weivel_standard_description *description,
                        const weivel_standard_described_type *type, const weivel_json_value *json, unsigned char *at);

/** The table the build under way records its definitions in; the runner builds one call at a time. */
static wire_crossings *building;

const weivel_standard_description *wire_contract_named(const char *name) {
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
    if (strcmp(name, "carries_description") == 0) {
        return wire_carries_description_description();
    }
    if (strcmp(name, "cancellable") == 0) {
        return wire_cancellable_description();
    }
    return strcmp(name, "ninefold") == 0 ? wire_ninefold_description() : NULL;
}

static weivel_status answers_ok(void) {
    return WEIVEL_STATUS_OK;
}

/** A definition laid out by `description`, its `size` whole and each operation `offered` marks answering OK. */
static void *make_definition(arena *owner, const weivel_standard_description *description, const uint8_t *offered) {
    const weivel_standard_described_type *type = type_named(description, description->definition);
    void (*operation)(void) = (void (*)(void))answers_ok;
    unsigned char *made;
    uint32_t size;
    size_t at;
    if (type == NULL || (made = take(owner, type->size)) == NULL) {
        return NULL;
    }
    size = (uint32_t)type->size;
    memcpy(made, &size, sizeof size);
    for (at = 0; at < description->operation_count; at++) {
        if (offered == NULL || ((offered[at / 8] >> (at % 8)) & 1u)) {
            memcpy(made + description->operations[at].offset, &operation, sizeof operation);
        }
    }
    return made;
}

static wire_crossing *crossing_of(wire_crossings *crossings, const void *pointer) {
    size_t at;
    for (at = 0; at < crossings->count; at++) {
        if (crossings->items[at].pointer == pointer) {
            return &crossings->items[at];
        }
    }
    return NULL;
}

static wire_crossing *crossing_with(wire_crossings *crossings, uint32_t whose, uint64_t id) {
    size_t at;
    for (at = 0; at < crossings->count; at++) {
        if (crossings->items[at].whose == whose && crossings->items[at].id == id) {
            return &crossings->items[at];
        }
    }
    return NULL;
}

static wire_crossing *record(wire_crossings *crossings, const void *pointer, uint32_t whose, uint64_t id,
                             const weivel_standard_description *description) {
    wire_crossing *made;
    if (pointer == NULL || crossings->count == WIRE_MOST_CROSSINGS) {
        return NULL;
    }
    made = &crossings->items[crossings->count++];
    made->pointer = pointer;
    made->whose = whose;
    made->id = id;
    made->description = description;
    return made;
}

void wire_crossings_begin(wire_crossings *crossings, arena *owner) {
    memset(crossings, 0, sizeof *crossings);
    crossings->owner = owner;
}

int wire_crossings_record(wire_crossings *crossings, uint64_t id, const weivel_standard_description *description) {
    return record(crossings, make_definition(crossings->owner, description, NULL), WEIVEL_STANDARD_WIRE_RECEIVERS, id,
                  description) != NULL;
}

/** The operations `json` names, as an offered mask over `description`'s; 0 for a name it does not hold. */
static int offers_of(const weivel_standard_description *description, const weivel_json_value *json, uint8_t *mask) {
    size_t at;
    memset(mask, 0, (description->operation_count + 7) / 8);
    if (weivel_json_kind_of(json) != WEIVEL_JSON_ARRAY) {
        return 0;
    }
    for (at = 0; at < weivel_json_array_length(json); at++) {
        size_t operation = wire_operation_named(description, weivel_json_as_string(weivel_json_array_at(json, at)));
        if (operation == SIZE_MAX) {
            return 0;
        }
        mask[operation / 8] = (uint8_t)(mask[operation / 8] | (1u << (operation % 8)));
    }
    return 1;
}

/** A definition as a vector writes it: null, the sender's with what it offers, or the receiver's own. */
static int build_definition(arena *owner, const weivel_standard_description *described, const weivel_json_value *json,
                            const void **pointer) {
    const weivel_json_value *senders = weivel_json_object_get(json, "senders");
    const weivel_json_value *receivers = weivel_json_object_get(json, "receivers");
    uint8_t mask[WIRE_MOST_CROSSINGS];
    uint64_t id = 0;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_NULL) {
        return 1;
    }
    if (described == NULL || building == NULL || weivel_json_kind_of(json) != WEIVEL_JSON_OBJECT ||
        described->operation_count > 8 * sizeof mask) {
        return 0;
    }
    if (senders != NULL && weivel_json_object_size(json) == 2 && read_unsigned(senders, UINT64_MAX, &id) &&
        offers_of(described, weivel_json_object_get(json, "offers"), mask)) {
        *pointer = make_definition(owner, described, mask);
        return record(building, *pointer, WEIVEL_STANDARD_WIRE_SENDERS, id, described) != NULL;
    }
    if (receivers != NULL && weivel_json_object_size(json) == 1 && read_unsigned(receivers, UINT64_MAX, &id)) {
        *pointer = make_definition(owner, described, NULL);
        return record(building, *pointer, WEIVEL_STANDARD_WIRE_RECEIVERS, id, described) != NULL;
    }
    return 0;
}

static int build_description(const weivel_json_value *json, const void **pointer) {
    if (weivel_json_kind_of(json) == WEIVEL_JSON_NULL) {
        return 1;
    }
    if (weivel_json_kind_of(json) != WEIVEL_JSON_OBJECT || weivel_json_object_size(json) != 1) {
        return 0;
    }
    *pointer = wire_contract_named(weivel_json_as_string(weivel_json_object_get(json, "contract")));
    return *pointer != NULL;
}

/** The nested description a DEFINITION's `type` names. */
static const weivel_standard_description *nested_named(const weivel_standard_description *description,
                                                       const char *name) {
    size_t at;
    for (at = 0; name != NULL && at < description->definition_count; at++) {
        if (strcmp(description->definitions[at]->definition, name) == 0) {
            return description->definitions[at];
        }
    }
    return NULL;
}

/** An integer kind within its width, or an F64; anything else is refused. */
static int build_scalar(uint32_t kind, const weivel_json_value *json, void *at) {
    uint64_t whole = 0;
    int64_t signed_whole = 0;
    double number = 0;
    uint32_t narrow;
    size_t size;
    switch (kind) {
    case WEIVEL_STANDARD_DESCRIBED_U32:
        if (!read_unsigned(json, UINT32_MAX, &whole)) {
            return 0;
        }
        narrow = (uint32_t)whole;
        memcpy(at, &narrow, sizeof narrow);
        return 1;
    case WEIVEL_STANDARD_DESCRIBED_U64:
        if (!read_unsigned(json, UINT64_MAX, &whole)) {
            return 0;
        }
        memcpy(at, &whole, sizeof whole);
        return 1;
    case WEIVEL_STANDARD_DESCRIBED_I64:
        if (!read_signed(json, &signed_whole)) {
            return 0;
        }
        memcpy(at, &signed_whole, sizeof signed_whole);
        return 1;
    case WEIVEL_STANDARD_DESCRIBED_F64:
        if (!read_double(json, &number)) {
            return 0;
        }
        memcpy(at, &number, sizeof number);
        return 1;
    case WEIVEL_STANDARD_DESCRIBED_SIZE:
        if (!read_unsigned(json, (uint64_t)SIZE_MAX, &whole)) {
            return 0;
        }
        size = (size_t)whole;
        memcpy(at, &size, sizeof size);
        return 1;
    default:
        return 0;
    }
}

static int build_element(arena *owner, const weivel_standard_description *description, const built_kind *kind,
                         const weivel_json_value *json, unsigned char *at) {
    if (kind->element == WEIVEL_STANDARD_DESCRIBED_STRUCT) {
        return build_struct(owner, description, type_named(description, kind->type), json, at);
    }
    if (kind->element == WEIVEL_STANDARD_DESCRIBED_VALUE) {
        return build_value(owner, json, (weivel_standard_value *)at);
    }
    return build_scalar(kind->element, json, at);
}

/** A list or null, the JSON kind every counted kind takes. */
static int is_list_or_null(const weivel_json_value *json) {
    weivel_json_kind kind = weivel_json_kind_of(json);
    return kind == WEIVEL_JSON_ARRAY || kind == WEIVEL_JSON_NULL;
}

/** Since wire version 3 TEXTS and BYTES carry their presence, so an empty list or string is held by a pointer. */
static int build_texts(arena *owner, const weivel_json_value *json, size_t count, const void **pointer) {
    const char **texts;
    size_t index;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_NULL) {
        return 1;
    }
    texts = take(owner, (count == 0 ? 1 : count) * sizeof *texts);
    if (texts == NULL || weivel_json_kind_of(json) != WEIVEL_JSON_ARRAY) {
        return 0;
    }
    for (index = 0; index < count; index++) {
        if (!read_text(owner, weivel_json_array_at(json, index), &texts[index])) {
            return 0;
        }
    }
    *pointer = texts;
    return 1;
}

static int build_array(arena *owner, const weivel_standard_description *description, const built_kind *kind,
                       const weivel_json_value *json, size_t count, const void **pointer) {
    size_t stride = element_size(description, kind);
    unsigned char *items = take(owner, count * stride);
    size_t index;
    if (items == NULL || stride == 0 || !is_list_or_null(json)) {
        return 0;
    }
    for (index = 0; index < count; index++) {
        if (!build_element(owner, description, kind, weivel_json_array_at(json, index), items + index * stride)) {
            return 0;
        }
    }
    *pointer = count == 0 ? NULL : items;
    return 1;
}

static int build_bytes(arena *owner, const weivel_json_value *json, size_t *count, const void **pointer) {
    uint8_t *bytes = NULL;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_NULL) {
        return 1;
    }
    if (weivel_json_kind_of(json) != WEIVEL_JSON_STRING ||
        !wire_bytes_of_hex(owner, weivel_json_as_string(json), &bytes, count)) {
        return 0;
    }
    *pointer = *count == 0 ? take(owner, 1) : bytes;
    return *pointer != NULL;
}

static int build_pointed(arena *owner, const weivel_standard_description *description, const built_kind *kind,
                         const weivel_json_value *json, const void **pointer) {
    built_kind element = {kind->element, kind->element, kind->type};
    size_t size = element_size(description, &element);
    void *pointed;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_NULL) {
        return 1;
    }
    pointed = take(owner, size);
    *pointer = pointed;
    return pointed != NULL && size != 0 && build_element(owner, description, &element, json, pointed);
}

static int build_handle(const weivel_json_value *json, const void **pointer) {
    uint64_t id = 0;
    if (weivel_json_kind_of(json) == WEIVEL_JSON_NULL) {
        return 1;
    }
    if (!read_unsigned(json, (uint64_t)UINTPTR_MAX, &id)) {
        return 0;
    }
    *pointer = (const void *)(uintptr_t)id;
    return 1;
}

/** Builds the pointer a kind held by address is, counting what it points at into `*count`. */
static int build_pointer_slot(arena *owner, const weivel_standard_description *description, const built_kind *kind,
                              const weivel_json_value *json, size_t *count, const void **pointer) {
    switch (kind->kind) {
    case WEIVEL_STANDARD_DESCRIBED_TEXT:
        return read_text(owner, json, (const char **)pointer);
    case WEIVEL_STANDARD_DESCRIBED_TEXTS:
        return build_texts(owner, json, *count, pointer);
    case WEIVEL_STANDARD_DESCRIBED_BYTES:
        return build_bytes(owner, json, count, pointer);
    case WEIVEL_STANDARD_DESCRIBED_ARRAY:
        return build_array(owner, description, kind, json, *count, pointer);
    case WEIVEL_STANDARD_DESCRIBED_POINTER:
        return build_pointed(owner, description, kind, json, pointer);
    case WEIVEL_STANDARD_DESCRIBED_HANDLE:
        return build_handle(json, pointer);
    case WEIVEL_STANDARD_DESCRIBED_DEFINITION:
        return build_definition(owner, nested_named(description, kind->type), json, pointer);
    case WEIVEL_STANDARD_DESCRIBED_DESCRIPTION:
        return build_description(json, pointer);
    default:
        return 0;
    }
}

static int is_held_by_address(uint32_t kind) {
    return kind == WEIVEL_STANDARD_DESCRIBED_TEXT || kind == WEIVEL_STANDARD_DESCRIBED_TEXTS ||
           kind == WEIVEL_STANDARD_DESCRIBED_BYTES || kind == WEIVEL_STANDARD_DESCRIBED_ARRAY ||
           kind == WEIVEL_STANDARD_DESCRIBED_POINTER || kind == WEIVEL_STANDARD_DESCRIBED_HANDLE ||
           kind == WEIVEL_STANDARD_DESCRIBED_DEFINITION || kind == WEIVEL_STANDARD_DESCRIBED_DESCRIPTION;
}

/** Builds one member or input at `at`, as C holds it; a counted kind answers its count. */
static int build_slot(arena *owner, const weivel_standard_description *description, const built_kind *kind,
                      const weivel_json_value *json, void *at, size_t *count) {
    const void *pointer = NULL;
    *count = weivel_json_kind_of(json) == WEIVEL_JSON_ARRAY ? weivel_json_array_length(json) : 0;
    if (kind->kind == WEIVEL_STANDARD_DESCRIBED_STRUCT) {
        return weivel_json_kind_of(json) == WEIVEL_JSON_OBJECT &&
               build_struct(owner, description, type_named(description, kind->type), json, at);
    }
    if (kind->kind == WEIVEL_STANDARD_DESCRIBED_VALUE) {
        return build_value(owner, json, at);
    }
    if (!is_held_by_address(kind->kind)) {
        return build_scalar(kind->kind, json, at);
    }
    if (!build_pointer_slot(owner, description, kind, json, count, &pointer)) {
        return 0;
    }
    memcpy(at, &pointer, sizeof pointer);
    return 1;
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

/** 1 when a vector may give the member: not the leading `size`, a STORAGE, or a SIZE counting another member. */
static int is_given_member(const weivel_standard_described_type *type, size_t member) {
    const weivel_standard_described_member *described = &type->members[member];
    size_t other;
    if ((member == 0 && strcmp(described->name, "size") == 0) ||
        described->kind == WEIVEL_STANDARD_DESCRIBED_STORAGE) {
        return 0;
    }
    for (other = 0; other < type->member_count; other++) {
        if (type->members[other].count != NULL && strcmp(type->members[other].count, described->name) == 0) {
            return 0;
        }
    }
    return 1;
}

/** 1 when every key of `json` names a member a vector may give. */
static int names_given_members(const weivel_standard_described_type *type, const weivel_json_value *json) {
    size_t key;
    size_t member;
    for (key = 0; key < weivel_json_object_size(json); key++) {
        int named = 0;
        for (member = 0; !named && member < type->member_count; member++) {
            named = strcmp(type->members[member].name, weivel_json_object_key_at(json, key)) == 0 &&
                    is_given_member(type, member);
        }
        if (!named) {
            return 0;
        }
    }
    return 1;
}

/** A described definition, built once the description beside it is, whatever their order in the struct. */
static int build_described(arena *owner, const weivel_standard_described_type *type,
                           const weivel_standard_described_member *described, const weivel_json_value *given,
                           unsigned char *at) {
    const weivel_standard_description *description = NULL;
    const void *pointer = NULL;
    size_t member;
    for (member = 0; member < type->member_count; member++) {
        if (strcmp(type->members[member].name, described->type) == 0) {
            memcpy(&description, at + type->members[member].offset, sizeof description);
        }
    }
    if (weivel_json_kind_of(given) != WEIVEL_JSON_NULL && description == NULL) {
        description = wire_probe_description();
    }
    if (!build_definition(owner, description, given, &pointer)) {
        return 0;
    }
    memcpy(at + described->offset, &pointer, sizeof pointer);
    return 1;
}

static int build_described_members(arena *owner, const weivel_standard_described_type *type,
                                   const weivel_json_value *json, unsigned char *at) {
    size_t member;
    for (member = 0; member < type->member_count; member++) {
        const weivel_standard_described_member *described = &type->members[member];
        const weivel_json_value *given = weivel_json_object_get(json, described->name);
        if (described->kind == WEIVEL_STANDARD_DESCRIBED_DESCRIBED_DEFINITION && given != NULL &&
            !build_described(owner, type, described, given, at)) {
            return 0;
        }
    }
    return 1;
}

static int build_struct(arena *owner, const weivel_standard_description *description,
                        const weivel_standard_described_type *type, const weivel_json_value *json, unsigned char *at) {
    size_t member;
    if (type == NULL || at == NULL || weivel_json_kind_of(json) != WEIVEL_JSON_OBJECT ||
        !names_given_members(type, json)) {
        return 0;
    }
    for (member = 0; member < type->member_count; member++) {
        const weivel_standard_described_member *described = &type->members[member];
        built_kind kind = {described->kind, described->element, described->type};
        const weivel_json_value *given = weivel_json_object_get(json, described->name);
        size_t count = 0;
        if (member == 0 && strcmp(described->name, "size") == 0) {
            uint32_t size = (uint32_t)type->size;
            memcpy(at, &size, sizeof size);
            continue;
        }
        if ((given == NULL && described->kind != WEIVEL_STANDARD_DESCRIBED_VALUE) ||
            described->kind == WEIVEL_STANDARD_DESCRIBED_DESCRIBED_DEFINITION) {
            continue;
        }
        if (!build_slot(owner, description, &kind, given, at + described->offset, &count)) {
            return 0;
        }
        write_count(type, described->count, at, count);
    }
    return build_described_members(owner, type, json, at);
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

static int is_counting_parameter(const weivel_standard_described_operation *operation, size_t at) {
    size_t other;
    for (other = 1; other < operation->parameter_count; other++) {
        if (operation->parameters[other].count != NULL &&
            strcmp(operation->parameters[other].count, operation->parameters[at + 1].name) == 0) {
            return 1;
        }
    }
    return 0;
}

/** 1 when every key of `value` names a parameter of the part that a vector may give, a counting SIZE never. */
static int names_given_parameters(const wire_call *call, weivel_standard_wire_part part,
                                  const weivel_json_value *value) {
    size_t key;
    for (key = 0; key < weivel_json_object_size(value); key++) {
        size_t at = parameter_named(call->operation, weivel_json_object_key_at(value, key));
        if (at == SIZE_MAX || !in_part(call->operation, at, part) || is_counting_parameter(call->operation, at)) {
            return 0;
        }
    }
    return 1;
}

static int build_input(arena *owner, const weivel_standard_description *description, wire_call *call, size_t at,
                       const weivel_json_value *given) {
    const weivel_standard_described_parameter *parameter = &call->operation->parameters[at + 1];
    built_kind kind = {parameter->kind, parameter->element, parameter->type};
    size_t counter = parameter_named(call->operation, parameter->count);
    size_t count = 0;
    if (!build_slot(owner, description, &kind, given, &call->slots[at], &count)) {
        return 0;
    }
    if (counter != SIZE_MAX) {
        memcpy(&call->slots[counter], &count, sizeof count);
    }
    return 1;
}

/** Builds into the consumer's empty answer; an operation that prepared none has no answer to build. */
static int build_answer(arena *owner, const weivel_standard_description *description, wire_call *call, size_t at,
                        const weivel_json_value *given) {
    const weivel_standard_described_parameter *parameter = &call->operation->parameters[at + 1];
    built_kind kind = {parameter->kind, parameter->element, parameter->type};
    size_t count = 0;
    if (call->slots[at].pointer == NULL) {
        return 0;
    }
    if (parameter->kind == WEIVEL_STANDARD_DESCRIBED_POINTER) {
        return build_struct(owner, description, type_named(description, parameter->type), given,
                            call->slots[at].pointer);
    }
    if (parameter->kind == WEIVEL_STANDARD_DESCRIBED_VALUE) {
        return build_value(owner, given, &((weivel_standard_value_tree *)call->slots[at].pointer)->root);
    }
    return build_slot(owner, description, &kind, given, call->slots[at].pointer, &count);
}

int wire_call_build(arena *owner, const weivel_standard_description *description, wire_call *call,
                    weivel_standard_wire_part part, const weivel_json_value *value, wire_crossings *crossings) {
    size_t at;
    if (weivel_json_kind_of(value) != WEIVEL_JSON_OBJECT || !names_given_parameters(call, part, value)) {
        return 0;
    }
    building = crossings;
    for (at = 0; at + 1 < call->operation->parameter_count; at++) {
        const weivel_json_value *given = weivel_json_object_get(value, call->operation->parameters[at + 1].name);
        int built;
        if (!in_part(call->operation, at, part) || given == NULL) {
            continue;
        }
        built = part == WEIVEL_STANDARD_WIRE_INPUTS ? build_input(owner, description, call, at, given)
                                                    : build_answer(owner, description, call, at, given);
        if (!built) {
            return 0;
        }
    }
    return !owner->failed;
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

static weivel_status name_definition(void *context, const weivel_standard_description *description,
                                     const void *definition, uint32_t *whose, uint64_t *id) {
    wire_crossing *crossed = crossing_of(context, definition);
    (void)description;
    if (crossed == NULL) {
        return WEIVEL_STATUS_REFUSED;
    }
    *whose = crossed->whose;
    *id = crossed->id;
    return WEIVEL_STATUS_OK;
}

static weivel_status find_definition(void *context, const weivel_standard_description *description, uint32_t whose,
                                     uint64_t id, const uint8_t *offered, size_t offered_length,
                                     const weivel_standard_description **recorded, const void **definition) {
    wire_crossings *crossings = context;
    wire_crossing *crossed = crossing_with(crossings, whose, id);
    (void)offered_length;
    if (crossed == NULL) {
        crossed = record(crossings, make_definition(crossings->owner, description, offered), whose, id, description);
    }
    if (crossed == NULL) {
        return WEIVEL_STATUS_OUT_OF_MEMORY;
    }
    *recorded = crossed->description;
    *definition = crossed->pointer;
    return WEIVEL_STATUS_OK;
}

static weivel_status hold_answer(void *context, size_t parameter, const void *answer, uint64_t *id) {
    wire_crossings *crossings = context;
    (void)answer;
    *id = parameter < WIRE_MOST_PARAMETERS && crossings->held[parameter] != 0 ? crossings->held[parameter] : 1;
    return WEIVEL_STATUS_OK;
}

static weivel_status held_answer(void *context, size_t parameter, const void *answer, uint64_t id) {
    wire_crossings *crossings = context;
    (void)answer;
    if (parameter < WIRE_MOST_PARAMETERS) {
        crossings->held[parameter] = id;
    }
    return WEIVEL_STATUS_OK;
}

weivel_standard_wire_handles wire_handles_of(wire_crossings *crossings) {
    weivel_standard_wire_handles handles;
    memset(&handles, 0, sizeof handles);
    handles.size = (uint32_t)sizeof handles;
    handles.context = crossings;
    handles.identify = identify_address;
    handles.find = find_address;
    handles.name_definition = name_definition;
    handles.find_definition = find_definition;
    handles.hold_answer = hold_answer;
    handles.held_answer = held_answer;
    return handles;
}
