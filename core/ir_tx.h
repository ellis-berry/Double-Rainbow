#pragma once

#include "codepack.h"

/** Raw signals longer than this are refused (see RAW_MAX_TOTAL_US in the generator). */
#define IR_TX_MAX_RAW_US 2000000u

/**
 * Transmit one code through the Flipper's IR LED (blocking, ~50-200 ms).
 * Returns false if the protocol is unknown or the transmitter is busy.
 */
bool ir_tx_send(const IrCode* code);
