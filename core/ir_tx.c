#include "ir_tx.h"

#include <infrared.h>
#include <infrared_transmit.h>

bool ir_tx_send(const IrCode* code) {
    if(furi_hal_infrared_is_busy()) return false;

    if(code->kind == IrCodeKindParsed) {
        InfraredProtocol protocol = infrared_get_protocol_by_name(code->protocol);
        if(protocol == InfraredProtocolUnknown) return false;

        InfraredMessage message = {
            .protocol = protocol,
            .address = code->address,
            .command = code->command,
            .repeat = false,
        };
        /* Same repeat count the stock Infrared app uses for a single press. */
        size_t times = infrared_get_protocol_min_repeat_count(protocol);
        infrared_send(&message, times > 0 ? (int)times : 1);
        return true;
    }

    if(code->kind == IrCodeKindRaw && code->timings_cnt > 0) {
        /* Refuse absurd recordings: sending is blocking until the last timing ends */
        uint64_t total_us = 0;
        for(uint16_t i = 0; i < code->timings_cnt; i++) total_us += code->timings[i];
        if(total_us > IR_TX_MAX_RAW_US) return false;

        infrared_send_raw_ext(
            code->timings, code->timings_cnt, true, code->frequency, code->duty_cycle);
        return true;
    }

    return false;
}
