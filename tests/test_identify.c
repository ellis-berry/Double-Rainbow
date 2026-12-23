/*
 * Host test for core/identify.c against a real .irrm index. From the repo root:
 *
 *   gcc -std=c11 -Wall -Wextra -O2 -I core \
 *       tests/test_identify.c core/identify.c -o /tmp/test_identify
 *   /tmp/test_identify files/led_lighting.irrm        # every remote
 *   /tmp/test_identify files/led_lighting.irrm 132    # answers for one remote
 *
 * For every remote, pretend it is the user's light, answer each question
 * truthfully and check the result contains that remote and only remotes with
 * exactly the same code set. Also exercises undo.
 */
#include "identify.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t* buf;
static size_t len;

static uint32_t rd32(size_t o) {
    return buf[o] | buf[o + 1] << 8 | buf[o + 2] << 16 | (uint32_t)buf[o + 3] << 24;
}
static uint16_t rd16(size_t o) {
    return (uint16_t)(buf[o] | buf[o + 1] << 8);
}

static bool same_set(const IdentifyData* d, uint16_t a, uint16_t b) {
    if(d->remote_len[a] != d->remote_len[b]) return false;
    return memcmp(
               d->codes_pool + d->remote_start[a],
               d->codes_pool + d->remote_start[b],
               d->remote_len[a] * sizeof(uint16_t)) == 0;
}

static bool truth_answer(const IdentifyData* d, const Identify* id, uint16_t truth) {
    uint16_t n;
    const uint16_t* batch = identify_batch(id, &n);
    for(uint16_t i = 0; i < n; i++)
        if(identify_remote_has_code(d, truth, batch[i])) return true;
    return false;
}

/* "script" mode: print the answers a user with remote `truth` would give */
static int script(const IdentifyData* d, Identify* id, uint16_t truth) {
    identify_reset(id);
    while(!identify_is_done(id)) {
        uint16_t n;
        identify_batch(id, &n);
        bool yes = truth_answer(d, id, truth);
        printf("%u %c", n, yes ? 'Y' : 'N');
        if(getenv("SHOW_BATCH")) {
            const uint16_t* b = identify_batch(id, &n);
            for(uint16_t i = 0; i < n; i++) printf(" %u", b[i]);
        }
        printf("\n");
        identify_answer(id, yes);
    }
    printf("result %u candidates %u\n", identify_candidate(id, 0), identify_candidate_count(id));
    return 0;
}

int main(int argc, char** argv) {
    if(argc != 2 && argc != 3) return 2;
    FILE* f = fopen(argv[1], "rb");
    if(!f) return perror("open"), 2;
    fseek(f, 0, SEEK_END);
    len = (size_t)ftell(f);
    rewind(f);
    buf = malloc(len);
    if(fread(buf, 1, len, f) != len) return 2;
    fclose(f);

    if(memcmp(buf, "IRRM", 4) != 0 || rd16(4) != 2) return fprintf(stderr, "bad header\n"), 1;
    uint32_t remotes = rd32(8), codes = rd32(12);
    const uint8_t* flags = buf + 16;
    size_t offs = 16 + codes;

    uint32_t* start = malloc(remotes * sizeof(uint32_t));
    uint16_t* rlen = malloc(remotes * sizeof(uint16_t));
    uint16_t* pool = malloc(len); /* generous */
    uint32_t pool_len = 0;
    for(uint32_t r = 0; r < remotes; r++) {
        size_t o = rd32(offs + 4 * r);
        o += 1 + buf[o]; /* name */
        o += 1 + buf[o]; /* file name */
        o += 1 + buf[o]; /* source path */
        uint16_t n = rd16(o);
        o += 2;
        start[r] = pool_len;
        rlen[r] = n;
        for(uint16_t k = 0; k < n; k++) pool[pool_len++] = rd16(o + 2 * k);
    }

    IdentifyData d = {
        .remote_count = (uint16_t)remotes,
        .code_count = (uint16_t)codes,
        .code_flags = flags,
        .codes_pool = pool,
        .remote_start = start,
        .remote_len = rlen,
    };
    Identify* id = identify_alloc(&d);
    if(argc == 3) return script(&d, id, (uint16_t)atoi(argv[2]));

    unsigned failures = 0, q_total = 0, q_max = 0, sent_total = 0;
    for(uint16_t truth = 0; truth < remotes; truth++) {
        identify_reset(id);
        unsigned q = 0;
        while(!identify_is_done(id)) {
            uint16_t n;
            identify_batch(id, &n);
            sent_total += n;
            identify_answer(id, truth_answer(&d, id, truth));
            q++;
        }
        q_total += q;
        if(q > q_max) q_max = q;

        bool found = false;
        for(uint16_t i = 0; i < identify_candidate_count(id); i++) {
            uint16_t r = identify_candidate(id, i);
            if(r == truth) found = true;
            if(!same_set(&d, r, truth)) {
                printf("FAIL truth %u: candidate %u has a different code set\n", truth, r);
                failures++;
            }
        }
        if(!found) {
            printf("FAIL truth %u: not among final candidates\n", truth);
            failures++;
        }
    }

    /* Undo: a wrong answer followed by undo must restore the same question */
    identify_reset(id);
    uint16_t before = identify_candidate_count(id);
    uint16_t n0;
    uint16_t first0 = identify_batch(id, &n0)[0];
    identify_answer(id, true);
    if(!identify_undo(id) || identify_candidate_count(id) != before ||
       identify_question_number(id) != 1 || identify_batch(id, &n0)[0] != first0) {
        printf("FAIL undo did not restore state\n");
        failures++;
    }
    if(identify_undo(id)) {
        printf("FAIL undo past the start succeeded\n");
        failures++;
    }

    printf(
        "%u remotes, %u codes: questions avg %.1f max %u, codes sent avg %.0f, failures %u\n",
        remotes,
        codes,
        (double)q_total / remotes,
        q_max,
        (double)sent_total / remotes,
        failures);
    identify_free(id);
    return failures ? 1 : 0;
}
