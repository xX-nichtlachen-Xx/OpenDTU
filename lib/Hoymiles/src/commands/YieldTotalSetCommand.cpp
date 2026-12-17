// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Copyright (C) 2024-2026 Thomas Basler and others
 */

/*
Writes the total yield (Wh) of each input to the EEPROM of the inverter.

The data is split into two frames, only the second one is answered:
* Sub command: 0x0100
* Input mask: one bit per input, 0x000F = inputs 1-4, 0x003F = inputs 1-6 (HMT-6T)
* Values: 32 bit big endian, one per bit set in the mask
* CRC16: calculated over sub command, mask and values

The inverter rejects the command if the number of values does not match the mask.
*/
#include "YieldTotalSetCommand.h"
#include "../inverters/InverterAbstract.h"
#include "crc.h"
#include <cstring>
#include <esp_log.h>

#undef TAG
static const char* TAG = "hoymiles";

#define YIELD_SET_MID_TIMEOUT_MS 50
#define YIELD_SET_LAST_TIMEOUT_MS 2000
#define YIELD_SET_FRAME_DATA_SIZE 16

YieldTotalSetCommand::YieldTotalSetCommand(InverterAbstract* inv, const uint64_t router_address)
    : CommandAbstract(inv, router_address)
{
    _payload[0] = 0x52;
    setTimeout(YIELD_SET_MID_TIMEOUT_MS);
}

String YieldTotalSetCommand::getCommandName() const
{
    return _isLast ? "YieldTotalSet (LAST)" : "YieldTotalSet";
}

void YieldTotalSetCommand::setValues(const uint32_t* valuesWh, const uint8_t valueCount, const uint8_t frameIndex)
{
    _isLast = (frameIndex == 2);

    // Up to four values always use the 4 input layout (mask 0x0F), missing values are sent as 0.
    const uint8_t inputCount = valueCount <= 4 ? 4 : YIELD_TOTAL_SET_MAX_VALUES;
    const uint16_t inputMask = (1 << inputCount) - 1;

    // Sub command, input mask, one value per input, CRC16
    uint8_t data[4 + YIELD_TOTAL_SET_MAX_VALUES * 4 + 2];
    uint8_t len = 0;
    data[len++] = 0x01;
    data[len++] = 0x00;
    data[len++] = inputMask >> 8;
    data[len++] = inputMask & 0xFF;
    for (uint8_t i = 0; i < inputCount; i++) {
        const uint32_t v = i < valueCount ? valuesWh[i] : 0;
        data[len++] = (v >> 24) & 0xFF;
        data[len++] = (v >> 16) & 0xFF;
        data[len++] = (v >> 8) & 0xFF;
        data[len++] = v & 0xFF;
    }
    const uint16_t c16 = crc16(data, len);
    data[len++] = c16 >> 8;
    data[len++] = c16 & 0xFF;

    if (!_isLast) {
        _payload[9] = 0x01;
        memcpy(&_payload[10], data, YIELD_SET_FRAME_DATA_SIZE);
        _payload_size = 10 + YIELD_SET_FRAME_DATA_SIZE;
        setTimeout(YIELD_SET_MID_TIMEOUT_MS);
        return;
    }

    _payload[9] = 0x82;
    memcpy(&_payload[10], &data[YIELD_SET_FRAME_DATA_SIZE], len - YIELD_SET_FRAME_DATA_SIZE);
    _payload_size = 10 + len - YIELD_SET_FRAME_DATA_SIZE;
    setTimeout(YIELD_SET_LAST_TIMEOUT_MS);
}

bool YieldTotalSetCommand::handleResponse(const fragment_t fragment[], const uint8_t max_fragment_id)
{
    if (!_isLast) {
        return false;
    }

    for (uint8_t i = 0; i < max_fragment_id; i++) {
        if (fragment[i].mainCmd != (_payload[0] | 0x80)) {
            ESP_LOGW(TAG, "YieldTotalSet: unexpected mainCmd 0x%02X (want 0x%02X)",
                fragment[i].mainCmd, static_cast<uint8_t>(_payload[0] | 0x80));
            _inv->onYieldTotalSetCompleted(false);
            return false;
        }
    }

    uint8_t state = 0xFF;
    uint16_t subEcho = 0xFFFF;
    if (max_fragment_id > 0 && fragment[0].len >= 4) {
        state = fragment[0].fragment[0];
        subEcho = (static_cast<uint16_t>(fragment[0].fragment[3]) << 8) | fragment[0].fragment[2];
    }

    const bool success = (state == 0 && subEcho == 0x0001);
    if (success) {
        ESP_LOGI(TAG, "YieldTotalSet: inverter reported success");
    } else {
        ESP_LOGW(TAG, "YieldTotalSet: inverter reported failure (state=0x%02X sub=0x%04X)", state, subEcho);
    }
    _inv->onYieldTotalSetCompleted(success);
    return true;
}

void YieldTotalSetCommand::gotTimeout()
{
    if (_isLast) {
        ESP_LOGW(TAG, "YieldTotalSet: timeout waiting for ack on last frame");
        _inv->onYieldTotalSetCompleted(false);
    }
    CommandAbstract::gotTimeout();
}

uint8_t YieldTotalSetCommand::getMaxResendCount() const
{
    return _isLast ? 3 : 0;
}

uint8_t YieldTotalSetCommand::getMaxRetransmitCount() const
{
    return 0;
}
