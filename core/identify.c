#include "identify.h"

#include <stdlib.h>
#include <string.h>

/* Bitsets over remotes */
#define BS_BYTES(n)   (((n) + 7u) / 8u)
#define BS_GET(bs, i) (((bs)[(i) >> 3] >> ((i) & 7u)) & 1u)
#define BS_SET(bs, i) ((bs)[(i) >> 3] |= (uint8_t)(1u << ((i) & 7u)))

struct Identify {
    const IdentifyData* data;
    size_t bs_bytes;

    uint8_t* alive;   /* candidates still possible */
    uint8_t* covered; /* candidates that contain a code of the current batch */
    uint16_t alive_count;
    uint16_t covered_count;

    uint16_t* gain;   /* [code_count] scratch */
    uint16_t* batch;  /* [code_count] */
    uint16_t batch_len;
    bool batch_poor;

    uint8_t* history; /* IDENTIFY_MAX_UNDO alive-bitsets */
    uint16_t history_len;
    uint16_t question; /* answered questions */
};

bool identify_remote_has_code(const IdentifyData* data, uint16_t remote, uint16_t code) {
    const uint16_t* codes = data->codes_pool + data->remote_start[remote];
    int32_t lo = 0, hi = (int32_t)data->remote_len[remote] - 1;
    while(lo <= hi) {
        int32_t mid = (lo + hi) / 2;
        if(codes[mid] == code) return true;
        if(codes[mid] < code)
            lo = mid + 1;
        else
            hi = mid - 1;
    }
    return false;
}

/* Greedy batch: add the code covering the most uncovered candidates until
 * about half are covered, never covering all of them (no information). */
static bool build_batch_with(Identify* id, bool allow_poor) {
    const IdentifyData* d = id->data;
    const uint16_t m = id->alive_count;
    const uint16_t target = (uint16_t)((m + 1) / 2);

    memset(id->covered, 0, id->bs_bytes);
    id->covered_count = 0;
    id->batch_len = 0;

    while(id->covered_count < target) {
        memset(id->gain, 0, sizeof(uint16_t) * d->code_count);
        for(uint16_t r = 0; r < d->remote_count; r++) {
            if(!BS_GET(id->alive, r) || BS_GET(id->covered, r)) continue;
            const uint16_t* codes = d->codes_pool + d->remote_start[r];
            for(uint16_t k = 0; k < d->remote_len[r]; k++) {
                uint16_t c = codes[k];
                if(!allow_poor && (d->code_flags[c] & IDENTIFY_FLAG_POOR_TEST)) continue;
                id->gain[c]++;
            }
        }

        int32_t best = -1;
        uint16_t best_gain = 0;
        for(uint16_t c = 0; c < d->code_count; c++) {
            uint16_t g = id->gain[c];
            if(g > best_gain && id->covered_count + g < m) {
                best = c;
                best_gain = g;
            }
        }
        if(best < 0) break;

        id->batch[id->batch_len++] = (uint16_t)best;
        for(uint16_t r = 0; r < d->remote_count; r++) {
            if(BS_GET(id->alive, r) && !BS_GET(id->covered, r) &&
               identify_remote_has_code(d, r, (uint16_t)best)) {
                BS_SET(id->covered, r);
                id->covered_count++;
            }
        }
    }
    return id->covered_count > 0 && id->covered_count < m;
}

static void build_batch(Identify* id) {
    id->batch_poor = false;
    if(id->alive_count < 2) {
        id->batch_len = 0;
        return;
    }
    if(build_batch_with(id, false)) return;
    id->batch_poor = true;
    if(build_batch_with(id, true)) return;
    id->batch_len = 0; /* remaining candidates are indistinguishable */
}

Identify* identify_alloc(const IdentifyData* data) {
    Identify* id = calloc(1, sizeof(Identify));
    id->data = data;
    id->bs_bytes = BS_BYTES(data->remote_count);
    id->alive = calloc(1, id->bs_bytes);
    id->covered = calloc(1, id->bs_bytes);
    id->gain = calloc(data->code_count, sizeof(uint16_t));
    id->batch = calloc(data->code_count, sizeof(uint16_t));
    id->history = calloc(IDENTIFY_MAX_UNDO, id->bs_bytes);
    identify_reset(id);
    return id;
}

void identify_free(Identify* id) {
    if(!id) return;
    free(id->alive);
    free(id->covered);
    free(id->gain);
    free(id->batch);
    free(id->history);
    free(id);
}

static uint16_t count_alive(const Identify* id) {
    uint16_t n = 0;
    for(uint16_t r = 0; r < id->data->remote_count; r++) n += BS_GET(id->alive, r);
    return n;
}

void identify_reset(Identify* id) {
    memset(id->alive, 0, id->bs_bytes);
    for(uint16_t r = 0; r < id->data->remote_count; r++) BS_SET(id->alive, r);
    id->alive_count = id->data->remote_count;
    id->history_len = 0;
    id->question = 0;
    build_batch(id);
}

bool identify_is_done(const Identify* id) {
    return id->batch_len == 0;
}

const uint16_t* identify_batch(const Identify* id, uint16_t* count) {
    *count = id->batch_len;
    return id->batch;
}

bool identify_batch_is_poor(const Identify* id) {
    return id->batch_poor;
}

void identify_answer(Identify* id, bool changed) {
    if(id->batch_len == 0) return;

    /* Save state for undo; drop the oldest entry when full */
    if(id->history_len == IDENTIFY_MAX_UNDO) {
        memmove(
            id->history, id->history + id->bs_bytes, (IDENTIFY_MAX_UNDO - 1) * id->bs_bytes);
        id->history_len--;
    }
    memcpy(id->history + id->history_len * id->bs_bytes, id->alive, id->bs_bytes);
    id->history_len++;

    /* Keep candidates whose "contains a batch code" matches the answer */
    for(size_t i = 0; i < id->bs_bytes; i++) {
        id->alive[i] &= changed ? id->covered[i] : (uint8_t)~id->covered[i];
    }
    id->alive_count = count_alive(id);
    id->question++;
    build_batch(id);
}

bool identify_undo(Identify* id) {
    if(id->history_len == 0) return false;
    id->history_len--;
    memcpy(id->alive, id->history + id->history_len * id->bs_bytes, id->bs_bytes);
    id->alive_count = count_alive(id);
    if(id->question) id->question--;
    build_batch(id);
    return true;
}

uint16_t identify_question_number(const Identify* id) {
    return (uint16_t)(id->question + 1);
}

uint16_t identify_candidate_count(const Identify* id) {
    return id->alive_count;
}

uint16_t identify_candidate(const Identify* id, uint16_t n) {
    for(uint16_t r = 0; r < id->data->remote_count; r++) {
        if(BS_GET(id->alive, r)) {
            if(n == 0) return r;
            n--;
        }
    }
    return 0xFFFF;
}
