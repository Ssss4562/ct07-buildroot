#pragma once
// Factory librilmtk request 37 uses proxy 2, separate from the URC reader.
// Queue individual results so two +CMT records in one read cannot overwrite each other.
struct delivery_ack {
    int stored, ims;
};
static struct delivery_ack pending[16];
static unsigned first_ack, ack_count;
static void queue_delivery_ack(int stored, int ims) {
    unsigned capacity = sizeof pending / sizeof pending[0];
    if (ack_count == capacity) {
        fprintf(stderr, "SMS ack queue full\n");
        return;
    }
    pending[(first_ack + ack_count++) % capacity] = (struct delivery_ack){stored, ims};
}
