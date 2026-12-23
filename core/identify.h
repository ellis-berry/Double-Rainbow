#pragma once

/**
 * Identify a remote by elimination ("group testing").
 *
 * Each question sends a *batch* of codes chosen so that about half of the
 * remaining candidate remotes contain at least one of them. "Did the lights
 * change?" then halves the candidates: ~8 questions for 177 LED remotes.
 *
 * Codes flagged IDENTIFY_FLAG_POOR_TEST (on/off, brightness, timers...) are
 * only used when nothing else can split the candidates, because their effect
 * may be invisible (e.g. "On" when the light is already on).
 *
 * Pure C (no Flipper APIs) so it can be unit-tested on a PC.
 */

#include <stdbool.h>
#include <stdint.h>

#define IDENTIFY_FLAG_POOR_TEST 0x01
#define IDENTIFY_MAX_UNDO       32

typedef struct {
    uint16_t remote_count;
    uint16_t code_count;
    const uint8_t* code_flags; /* [code_count] */
    /* Remote r contains the sorted code indices
     * codes_pool[remote_start[r] .. remote_start[r] + remote_len[r]) */
    const uint16_t* codes_pool;
    const uint32_t* remote_start;
    const uint16_t* remote_len;
} IdentifyData;

typedef struct Identify Identify;

Identify* identify_alloc(const IdentifyData* data);
void identify_free(Identify* id);

/** Start over with every remote as a candidate and build the first batch. */
void identify_reset(Identify* id);

/** True when no batch can split the candidates any further. */
bool identify_is_done(const Identify* id);

/** Codes to send for the current question (valid until the next call that changes state). */
const uint16_t* identify_batch(const Identify* id, uint16_t* count);

/** True if the current batch had to use poor-test codes. */
bool identify_batch_is_poor(const Identify* id);

/** Record the answer to the current question and build the next batch. */
void identify_answer(Identify* id, bool changed);

/** Undo the last answer. Returns false if there is nothing to undo. */
bool identify_undo(Identify* id);

uint16_t identify_question_number(const Identify* id); /* 1-based */
uint16_t identify_candidate_count(const Identify* id);

/** n-th remaining candidate (0-based), or 0xFFFF if out of range. */
uint16_t identify_candidate(const Identify* id, uint16_t n);

/** True if remote r contains code c. */
bool identify_remote_has_code(const IdentifyData* data, uint16_t remote, uint16_t code);
