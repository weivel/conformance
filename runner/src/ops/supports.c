#include "adapters.h"
#include "facts.h"
#include "session.h"

static const char *axis_name(uint32_t axis) {
    switch (axis) {
    case WEIVEL_AXIS_APPLICATION:
        return "application";
    case WEIVEL_AXIS_CONTRACT:
        return "contract";
    default:
        return NULL;
    }
}

static int host_options(arena *owner, const weivel_json_value *host, weivel_core_options *options) {
    return facts_strings(owner, weivel_json_object_get(host, "applications"), &options->applications);
}

/** Reads the run's `others`, each `{ facts, offers?, active? }`, into `offers`. */
static int host_others(arena *owner, const weivel_json_value *host, weivel_offers *offers) {
    const weivel_json_value *others = weivel_json_object_get(host, "others");
    size_t count = weivel_json_array_length(others);
    weivel_other *read = count == 0 ? NULL : arena_take(owner, count, sizeof *read);
    size_t at;
    if (count > 0 && read == NULL) {
        return 0;
    }
    for (at = 0; at < count; at++) {
        const weivel_json_value *other = weivel_json_array_at(others, at);
        const weivel_json_value *active = weivel_json_object_get(other, "active");
        weivel_manifest *manifest = arena_take(owner, 1, sizeof *manifest);
        int is_active = 0;
        read[at].size = (uint32_t)sizeof *read;
        if (manifest == NULL || (active != NULL && !weivel_json_as_bool(active, &is_active)) ||
            !facts_manifest(owner, weivel_json_object_get(other, "facts"), manifest) ||
            !facts_contracts(owner, weivel_json_object_get(other, "offers"), &read[at].contracts)) {
            return 0;
        }
        read[at].manifest = manifest;
        read[at].active = (uint32_t)is_active;
    }
    offers->others.items = read;
    offers->others.count = (uint32_t)count;
    return 1;
}

/** The offers `host` names, into `offers`; 1 with `*given` 0 when it names none, so no contract is compared. */
static int host_offers(arena *owner, const weivel_json_value *host, weivel_offers *offers, int *given) {
    const weivel_json_value *offered = weivel_json_object_get(host, "offers");
    const weivel_json_value *complete = weivel_json_object_get(host, "complete");
    int is_complete = 0;
    *given = offered != NULL;
    if (complete != NULL && !weivel_json_as_bool(complete, &is_complete)) {
        return 0;
    }
    offers->complete = (uint32_t)is_complete;
    return facts_contracts(owner, offered, &offers->contracts) && host_others(owner, host, offers);
}

static void write_shortfalls(answer_writer *answer, const weivel_support *support) {
    uint32_t at;
    answer_begin_array(answer);
    for (at = 0; at < support->shortfall_count; at++) {
        const weivel_shortfall *shortfall = &support->shortfalls[at];
        answer_begin_object(answer);
        answer_key(answer, "id");
        answer_string(answer, shortfall->id);
        answer_key(answer, "builtWith");
        answer_int(answer, shortfall->built_with);
        answer_key(answer, "offered");
        answer_int(answer, shortfall->offered);
        answer_end_object(answer);
    }
    answer_end_array(answer);
}

static void write_support(answer_writer *answer, const weivel_support *support) {
    const char *axis = axis_name(support->axis);
    session_refusal refusal;
    answer_begin_object(answer);
    answer_key(answer, "supported");
    answer_bool(answer, support->supported != 0);
    answer_key(answer, "refusal");
    refusal.code = support->refusal.code;
    refusal.detail = support->refusal.detail;
    refusal.fix = support->refusal.fix;
    refusal.subject = support->subject;
    refusal.has_fix = support->has_fix;
    session_answer_refusal(answer, &refusal);
    answer_key(answer, "axis");
    if (axis == NULL) {
        answer_null(answer);
    } else {
        answer_string(answer, axis);
    }
    answer_key(answer, "shortfalls");
    write_shortfalls(answer, support);
    answer_end_object(answer);
}

static int ask_supports(core_session *session, const weivel_manifest *facts, const weivel_offers *offers,
                        answer_writer *answer) {
    weivel_support support = WEIVEL_INIT(weivel_support);
    weivel_status status = weivel_supports(session->core, facts, offers, &support, NULL);
    session_drain(session);
    if (status != WEIVEL_STATUS_OK) {
        return 0;
    }
    write_support(answer, &support);
    weivel_support_release(&support);
    return !session->failed;
}

int adapter_supports(const weivel_json_value *given, answer_writer *answer) {
    const weivel_json_value *host = weivel_json_object_get(given, "host");
    arena owner;
    weivel_core_options options = WEIVEL_INIT(weivel_core_options);
    weivel_offers offers = WEIVEL_INIT(weivel_offers);
    weivel_manifest facts;
    core_session session;
    int compares = 0;
    int answered = 0;
    arena_init(&owner);
    if (host_options(&owner, host, &options) && host_offers(&owner, host, &offers, &compares) &&
        facts_manifest(&owner, weivel_json_object_get(given, "facts"), &facts) &&
        session_open(&session, &options, NULL, NULL)) {
        answered = ask_supports(&session, &facts, compares ? &offers : NULL, answer);
        session_close(&session);
    }
    arena_release(&owner);
    return answered;
}
