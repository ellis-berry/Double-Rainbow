#include "subghz_tx.h"

#include <furi.h>
#include <furi_hal.h>
#include <lib/flipper_format/flipper_format_i.h>
#include <lib/subghz/devices/devices.h>
#include <lib/subghz/devices/cc1101_int/cc1101_int_interconnect.h>
#include <lib/subghz/environment.h>
#include <lib/subghz/subghz_protocol_registry.h>
#include <lib/subghz/transmitter.h>
#include <lib/toolbox/level_duration.h>
#include <lib/toolbox/stream/stream.h>

/* Give up on a transmission that never reports completion */
#define SUBGHZ_TX_TIMEOUT_MS 3000

struct SubGhzTx {
    const SubGhzDevice* device;
    SubGhzEnvironment* environment;
};

typedef struct {
    const int32_t* timings;
    uint16_t count;
    uint16_t position;
} RawPlayer;

/* Called from the radio's interrupt: no allocation, no blocking */
static LevelDuration raw_player_yield(void* context) {
    RawPlayer* player = context;
    if(player->position >= player->count) return level_duration_reset();
    int32_t timing = player->timings[player->position++];
    return level_duration_make(timing > 0, (uint32_t)(timing > 0 ? timing : -timing));
}

SubGhzTx* subghz_tx_alloc(void) {
    SubGhzTx* tx = malloc(sizeof(SubGhzTx));
    tx->environment = subghz_environment_alloc();
    subghz_environment_set_protocol_registry(tx->environment, &subghz_protocol_registry);

    subghz_devices_init();
    tx->device = subghz_devices_get_by_name(SUBGHZ_DEVICE_CC1101_INT_NAME);
    subghz_devices_reset(tx->device);
    subghz_devices_idle(tx->device);
    subghz_devices_sleep(tx->device);
    return tx;
}

void subghz_tx_free(SubGhzTx* tx) {
    subghz_devices_sleep(tx->device);
    subghz_devices_deinit();
    subghz_environment_free(tx->environment);
    free(tx);
}

/* Tune, transmit what `yield` produces, and put the radio back to sleep. */
static bool subghz_tx_run(SubGhzTx* tx, const SubGhzCode* code, void* yield, void* context) {
    const SubGhzDevice* device = tx->device;
    FuriHalSubGhzPreset preset = code->preset == SubGhzCodePresetOok270 ?
                                     FuriHalSubGhzPresetOok270Async :
                                     FuriHalSubGhzPresetOok650Async;

    subghz_devices_reset(device);
    subghz_devices_idle(device);
    subghz_devices_load_preset(device, preset, NULL);
    subghz_devices_set_frequency(device, code->frequency);

    furi_hal_power_suppress_charge_enter();
    bool started = subghz_devices_set_tx(device) &&
                   subghz_devices_start_async_tx(device, yield, context);
    if(started) {
        uint32_t deadline = furi_get_tick() + furi_ms_to_ticks(SUBGHZ_TX_TIMEOUT_MS);
        while(!subghz_devices_is_async_complete_tx(device) && furi_get_tick() < deadline) {
            furi_delay_ms(5);
        }
        subghz_devices_stop_async_tx(device);
    }
    subghz_devices_idle(device);
    subghz_devices_sleep(device);
    furi_hal_power_suppress_charge_exit();
    return started;
}

static bool subghz_tx_send_key(SubGhzTx* tx, const SubGhzCode* code) {
    bool sent = false;
    FlipperFormat* format = flipper_format_string_alloc();
    FuriString* protocol = furi_string_alloc();
    SubGhzTransmitter* transmitter = NULL;
    do {
        Stream* stream = flipper_format_get_raw_stream(format);
        if(stream_write(stream, (const uint8_t*)code->key_text, code->key_text_len) !=
           code->key_text_len) {
            break;
        }
        if(!flipper_format_rewind(format) ||
           !flipper_format_read_string(format, "Protocol", protocol)) {
            break;
        }
        /* NULL for protocols without an encoder (receive-only, rolling codes) */
        transmitter =
            subghz_transmitter_alloc_init(tx->environment, furi_string_get_cstr(protocol));
        if(!transmitter) break;
        if(!flipper_format_rewind(format) ||
           subghz_transmitter_deserialize(transmitter, format) != SubGhzProtocolStatusOk) {
            break;
        }
        sent = subghz_tx_run(tx, code, subghz_transmitter_yield, transmitter);
    } while(false);
    if(transmitter) subghz_transmitter_free(transmitter);
    furi_string_free(protocol);
    flipper_format_free(format);
    return sent;
}

static bool subghz_tx_send_raw(SubGhzTx* tx, const SubGhzCode* code) {
    if(code->timings_cnt == 0 || code->timings[0] <= 0) return false;
    uint32_t total_us = 0;
    for(uint16_t i = 0; i < code->timings_cnt; i++) {
        int32_t timing = code->timings[i];
        if(timing == 0) return false;
        total_us += (uint32_t)(timing > 0 ? timing : -timing);
        if(total_us > SUBGHZ_TX_MAX_RAW_US) return false;
    }
    RawPlayer player = {.timings = code->timings, .count = code->timings_cnt, .position = 0};
    return subghz_tx_run(tx, code, raw_player_yield, &player);
}

bool subghz_tx_send(SubGhzTx* tx, const SubGhzCode* code) {
    if(!subghz_devices_is_frequency_valid(tx->device, code->frequency) ||
       !furi_hal_region_is_frequency_allowed(code->frequency)) {
        return false;
    }
    switch(code->kind) {
    case SubGhzCodeKindKey:
        return subghz_tx_send_key(tx, code);
    case SubGhzCodeKindRaw:
        return subghz_tx_send_raw(tx, code);
    default:
        return false;
    }
}
