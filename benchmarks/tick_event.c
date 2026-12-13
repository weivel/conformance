#include "tick_rows.h"

#include <stdlib.h>
#include <string.h>

#include "tick_world_step.h"
#include "weivel/event_bus.h"

#define STEP_TOPIC "tick.step"

/** What the subscriber's listener steps: the world and frame of the delivery under way. */
typedef struct listened_world {
    tick_body *bodies;
    int count;
    uint64_t frame;
    int stepped;
} listened_world;

struct tick_events {
    weivel_standard_event_bus *bus;
    const weivel_standard_events *host;
    const weivel_standard_events *physics;
    weivel_standard_event_subscription *subscription;
    listened_world world;
};

/** Steps the body the event's payload names; a body outside the world, or a dropped event, fails the frame. */
static weivel_status hear(void *context, const weivel_standard_event *event) {
    listened_world *world = context;
    double index = event->payload.number;
    tick_body *body;
    if (event->dropped != 0 || index < 0 || index >= world->count) {
        world->stepped = 0;
        return WEIVEL_STATUS_OK;
    }
    body = &world->bodies[(int)index];
    world->stepped &= tick_world_step(NULL, world->frame, body->x, body->y, body->velocity_x, body->velocity_y,
                                      &body->x, &body->y, &body->velocity_x, &body->velocity_y) == WEIVEL_STATUS_OK;
    return WEIVEL_STATUS_OK;
}

static int open_plugin(tick_events *events, const char *publisher, const weivel_event_declarations *declarations,
                       const weivel_standard_events **definition) {
    return weivel_standard_event_bus_open(events->bus, publisher, declarations, definition) == WEIVEL_STATUS_OK;
}

static int open_plugins(tick_events *events) {
    static const char *const TOPICS[1] = {STEP_TOPIC};
    weivel_event_declarations publishes;
    weivel_event_declarations subscribes;
    weivel_standard_event_listener listener;
    memset(&publishes, 0, sizeof publishes);
    memset(&subscribes, 0, sizeof subscribes);
    publishes.publishes.items = TOPICS;
    publishes.publishes.count = 1;
    subscribes.subscribes.items = TOPICS;
    subscribes.subscribes.count = 1;
    memset(&listener, 0, sizeof listener);
    listener.size = (uint32_t)sizeof listener;
    listener.context = &events->world;
    listener.hear = hear;
    return open_plugin(events, "tick.host", &publishes, &events->host) &&
           open_plugin(events, "tick.physics", &subscribes, &events->physics) &&
           events->physics->subscribe(events->physics->context, STEP_TOPIC, &listener, &events->subscription,
                                      NULL) == WEIVEL_STATUS_OK;
}

tick_events *tick_events_open(int bodies) {
    weivel_standard_event_bus_options options;
    tick_events *events = calloc(1, sizeof *events);
    if (events == NULL) {
        return NULL;
    }
    memset(&options, 0, sizeof options);
    options.size = (uint32_t)sizeof options;
    options.queue_capacity = (uint32_t)bodies;
    if (weivel_standard_event_bus_create(&options, &events->bus) != WEIVEL_STATUS_OK || !open_plugins(events)) {
        tick_events_close(events);
        return NULL;
    }
    return events;
}

int tick_frame_event(void *path, tick_body *bodies, int count, uint64_t frame) {
    tick_events *events = path;
    const weivel_standard_events *host = events->host;
    weivel_standard_value payload;
    int published = 1;
    int at;
    memset(&payload, 0, sizeof payload);
    payload.kind = WEIVEL_STANDARD_VALUE_NUMBER;
    for (at = 0; at < count; at++) {
        payload.number = (double)at;
        published &= host->publish(host->context, STEP_TOPIC, &payload, NULL) == WEIVEL_STATUS_OK;
    }
    events->world.bodies = bodies;
    events->world.count = count;
    events->world.frame = frame;
    events->world.stepped = 1;
    return published && weivel_standard_event_bus_deliver(events->bus) == WEIVEL_STATUS_OK && events->world.stepped;
}

void tick_events_close(tick_events *events) {
    if (events == NULL) {
        return;
    }
    if (events->subscription != NULL) {
        events->physics->release_subscription(events->physics->context, events->subscription);
    }
    weivel_standard_event_bus_destroy(events->bus);
    free(events);
}
