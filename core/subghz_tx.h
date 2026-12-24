#pragma once

#include "subghz_pack.h"

/** Raw codes longer than this are refused (see RAW_MAX_US in the generator). */
#define SUBGHZ_TX_MAX_RAW_US 1500000u

typedef struct SubGhzTx SubGhzTx;

/** Claims the built-in radio until subghz_tx_free(). */
SubGhzTx* subghz_tx_alloc(void);
void subghz_tx_free(SubGhzTx* tx);

/**
 * Transmit one code (blocking, ~0.2 s for a key, up to ~0.7 s for raw).
 * Returns false without transmitting if the frequency is not allowed in the
 * Flipper's region, the protocol has no encoder, or the code is malformed.
 */
bool subghz_tx_send(SubGhzTx* tx, const SubGhzCode* code);
