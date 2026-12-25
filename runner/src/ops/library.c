#include "adapters.h"
#include "json_text.h"
#include "standard_refusal.h"

#include <weivel/library.h>

#include <string.h>

static void answer_text_or_null(answer_writer *answer, const char *text) {
    if (text == NULL) {
        answer_null(answer);
    } else {
        answer_string(answer, text);
    }
}

static void write_function(answer_writer *answer, const weivel_standard_library_function *function) {
    answer_begin_object(answer);
    answer_key(answer, "name");
    answer_string(answer, function->name);
    answer_key(answer, "symbol");
    answer_string(answer, function->symbol);
    answer_key(answer, "kind");
    if (function->kind == WEIVEL_STANDARD_FUNCTION_BYTES) {
        answer_string(answer, "bytes");
    } else {
        answer_int(answer, function->kind);
    }
    answer_end_object(answer);
}

static void write_functions(answer_writer *answer, const weivel_standard_library_service *service) {
    size_t function;
    answer_key(answer, "functions");
    answer_begin_array(answer);
    for (function = 0; function < service->function_count; function++) {
        write_function(answer, &service->functions[function]);
    }
    answer_end_array(answer);
}

/** A service without functions serves a table, which is all the standard says of its kind. */
static void write_service(answer_writer *answer, const weivel_standard_library_service *service) {
    answer_begin_object(answer);
    answer_key(answer, "id");
    answer_string(answer, service->id);
    answer_key(answer, "revision");
    answer_int(answer, service->revision);
    if (service->host_only) {
        answer_key(answer, "hostOnly");
        answer_bool(answer, 1);
    }
    if (service->function_count == 0) {
        answer_key(answer, "kind");
        answer_string(answer, "definition");
    } else {
        write_functions(answer, service);
    }
    answer_end_object(answer);
}

static void write_services(answer_writer *answer, const weivel_standard_library *library) {
    size_t service;
    answer_begin_array(answer);
    for (service = 0; service < library->service_count; service++) {
        write_service(answer, &library->services[service]);
    }
    answer_end_array(answer);
}

static void write_contract(answer_writer *answer, const char *id_key, const char *id, uint32_t revision) {
    answer_begin_object(answer);
    answer_key(answer, id_key);
    answer_string(answer, id);
    answer_key(answer, "revision");
    answer_int(answer, revision);
    answer_end_object(answer);
}

static void write_contracts(answer_writer *answer, const weivel_standard_library *library) {
    size_t contract;
    answer_begin_array(answer);
    for (contract = 0; contract < library->contract_count; contract++) {
        write_contract(answer, "capability", library->contracts[contract].capability,
                       library->contracts[contract].revision);
    }
    answer_end_array(answer);
}

static void write_made_at_run_time(answer_writer *answer, const weivel_standard_library *library) {
    size_t made;
    answer_begin_array(answer);
    for (made = 0; made < library->made_at_run_time_count; made++) {
        write_contract(answer, "id", library->made_at_run_time[made].id, library->made_at_run_time[made].revision);
    }
    answer_end_array(answer);
}

static int write_reading(answer_writer *answer, weivel_status status, const weivel_standard_library *library,
                         const weivel_standard_refusal *refusal) {
    int refusal_answered;
    answer_begin_object(answer);
    answer_key(answer, "read");
    answer_bool(answer, status == WEIVEL_STATUS_OK);
    if (status == WEIVEL_STATUS_OK) {
        answer_key(answer, "release");
        answer_text_or_null(answer, library->release);
        answer_key(answer, "describedBy");
        answer_text_or_null(answer, library->described_by);
        answer_key(answer, "services");
        write_services(answer, library);
        answer_key(answer, "contracts");
        write_contracts(answer, library);
        answer_key(answer, "madeAtRunTime");
        write_made_at_run_time(answer, library);
    }
    answer_key(answer, "path");
    answer_text_or_null(answer, refusal->path);
    answer_key(answer, "refusal");
    refusal_answered = standard_answer_refusal(answer, refusal);
    answer_end_object(answer);
    return refusal_answered;
}

static int ask_read_library(const char *declaration, answer_writer *answer) {
    weivel_standard_library library = WEIVEL_INIT(weivel_standard_library);
    weivel_standard_refusal refusal = WEIVEL_INIT(weivel_standard_refusal);
    weivel_status status = weivel_standard_read_library(declaration, strlen(declaration), &library, &refusal);
    int answered = (status == WEIVEL_STATUS_OK || status == WEIVEL_STATUS_REFUSED) &&
                   standard_refusal_is_answerable(&refusal) && write_reading(answer, status, &library, &refusal);
    weivel_standard_library_release(&library);
    weivel_standard_refusal_release(&refusal);
    return answered;
}

int adapter_library(const weivel_json_value *given, answer_writer *answer) {
    answer_writer declaration;
    const weivel_json_value *document = weivel_json_object_get(given, "declaration");
    int answered = 0;
    answer_init(&declaration);
    if (document != NULL && json_text_write(document, &declaration) && answer_is_complete(&declaration)) {
        answered = ask_read_library(answer_text(&declaration), answer);
    }
    answer_release(&declaration);
    return answered;
}
