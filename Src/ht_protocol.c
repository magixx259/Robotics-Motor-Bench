#include "ht_protocol.h"

#include <float.h>
#include <math.h>
#include <string.h>

_Static_assert(sizeof(float) == 4 && FLT_RADIX == 2 && FLT_MANT_DIG == 24,
               "HighTorque requires IEEE 754 binary32");

enum {
    HT_REQUEST = 0x8000,
    GD_INT16 = 0x10000,
    GD_FLOAT = 0x30000,
    GD_VERSION = 0x04,
    GD_MODEL = 0x07,
    GD_STATUS = 0x0C,
    GD_STOP = 0x01,
    GD_CURRENT = 0x1A,
    LEGACY_STOP = 0x00,
    LEGACY_CURRENT = 0x09,
};

/*
 * Legacy v3.1.2 register reads: mode (int8), position/velocity/torque
 * (three floats), then temperature/fault (two int8 values).
 */
static const uint8_t legacy_status[] = {0x11, 0x00, 0x1F, 0x01, 0x12, 0x0E};

static void put_float(uint8_t *data, float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    for (unsigned i = 0; i < 4U; ++i) {
        data[i] = (uint8_t)(bits >> (8U * i));
    }
}

static float get_float(const uint8_t *data)
{
    uint32_t bits = 0;
    for (unsigned i = 0; i < 4U; ++i) {
        bits |= (uint32_t)data[i] << (8U * i);
    }
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

static uint32_t reply_id(uint32_t prefix, uint8_t node)
{
    return prefix | ((uint32_t)node << 8);
}

HtFrame ht_read_version(HtProtocol protocol, uint8_t node)
{
    if (protocol == HT_PROTOCOL_GD) {
        /* Null control byte with a version query. No legacy write can fit. */
        return (HtFrame){.id = GD_INT16 | HT_REQUEST | node, .dlc_bytes = 2,
                         .data = {0x00, GD_VERSION}};
    }
    /* Legacy read of 0x135. 0x15 is absent from the GD command-mode table. */
    return (HtFrame){.id = HT_REQUEST | node, .dlc_bytes = 3,
                     .data = {0x15, 0xB5, 0x02}};
}

HtFrame ht_read_model(uint8_t node)
{
    return (HtFrame){.id = GD_INT16 | HT_REQUEST | node, .dlc_bytes = 2,
                     .data = {0x00, GD_MODEL}};
}

HtFrame ht_read_feedback(HtProtocol protocol, uint8_t node)
{
    if (protocol == HT_PROTOCOL_GD) {
        return (HtFrame){.id = GD_FLOAT | HT_REQUEST | node, .dlc_bytes = 2,
                         .data = {0x00, GD_STATUS}};
    }
    HtFrame frame = {.id = HT_REQUEST | node, .dlc_bytes = sizeof(legacy_status)};
    memcpy(frame.data, legacy_status, sizeof(legacy_status));
    return frame;
}

HtFrame ht_stop(HtProtocol protocol, uint8_t node)
{
    if (protocol == HT_PROTOCOL_GD) {
        return (HtFrame){.id = GD_FLOAT | HT_REQUEST | node, .dlc_bytes = 2,
                         .data = {GD_STOP, GD_STATUS}};
    }
    HtFrame frame = {.id = HT_REQUEST | node, .dlc_bytes = 12,
                     .data = {0x01, 0x00, LEGACY_STOP}};
    memcpy(&frame.data[3], legacy_status, sizeof(legacy_status));
    memset(&frame.data[9], 0x50, 3);
    return frame;
}

HtFrame ht_q_current(HtProtocol protocol, uint8_t node, float q_a)
{
    if (protocol == HT_PROTOCOL_GD) {
        HtFrame frame = {.id = GD_FLOAT | HT_REQUEST | node, .dlc_bytes = 12,
                         .data = {GD_CURRENT, GD_STATUS}};
        /* SDK v4.1.0 order is d, q. The zero-initialized d field stays at 0 A. */
        put_float(&frame.data[6], q_a);
        return frame;
    }
    HtFrame frame = {.id = HT_REQUEST | node, .dlc_bytes = 20,
                     .data = {0x01, 0x00, LEGACY_CURRENT, 0x0E, 0x1C}};
    /* v3.1.2 writes registers 0x1C (q) and 0x1D (d), in that order. */
    put_float(&frame.data[5], q_a);
    memcpy(&frame.data[13], legacy_status, sizeof(legacy_status));
    frame.data[19] = 0x50;
    return frame;
}

HtFrame ht_gd_trajectory(uint8_t node, float target_turns, float speed_rps, float acceleration_rps2)
{
    HtFrame frame = {.id = GD_FLOAT | HT_REQUEST | node, .dlc_bytes = 16,
                     .data = {HT_GD_TRAJECTORY_MODE, GD_STATUS}};
    put_float(&frame.data[2], target_turns);
    put_float(&frame.data[6], speed_rps);
    put_float(&frame.data[10], acceleration_rps2);
    return frame;
}

bool ht_parse_version(const HtFrame *frame, HtProtocol protocol, uint8_t node, HtVersion *out)
{
    const uint8_t *data = frame->data;
    if (protocol == HT_PROTOCOL_GD) {
        if (frame->id != reply_id(GD_INT16, node) || frame->dlc_bytes != 4U ||
            data[0] != GD_VERSION || data[3] == 0xFFU ||
            (data[1] == 0U && data[2] == 0U && data[3] == 0U)) {
            return false;
        }
        *out = (HtVersion){.major = data[3], .minor = data[2], .patch = data[1]};
        return true;
    }
    if (frame->id != reply_id(0, node) || frame->dlc_bytes != 5U ||
        data[0] != 0x25U || data[1] != 0xB5U || data[2] != 0x02U ||
        (data[3] == 0U && data[4] == 0U) || data[4] == 0xFFU) {
        return false;
    }
    *out = (HtVersion){.major = data[4] >> 4,
                       .minor = (uint8_t)(((data[4] & 0x0FU) << 4) | (data[3] >> 4)),
                       .patch = data[3] & 0x0FU};
    return true;
}

bool ht_parse_model(const HtFrame *frame, uint8_t node, char out[HT_MODEL_CAPACITY])
{
    const uint8_t *data = frame->data;
    if (frame->id != reply_id(GD_INT16, node) || frame->dlc_bytes < 3U ||
        data[0] != GD_MODEL || data[1] == 0U ||
        data[1] >= HT_MODEL_CAPACITY || data[1] + 2U > frame->dlc_bytes) {
        return false;
    }
    const size_t length = data[1];
    for (size_t i = 0; i < length; ++i) {
        if (data[i + 2U] < 0x20U || data[i + 2U] > 0x7EU) {
            return false;
        }
    }
    memset(out, 0, HT_MODEL_CAPACITY);
    memcpy(out, &data[2], length);
    return true;
}

bool ht_parse_feedback(const HtFrame *frame, HtProtocol protocol, uint8_t node, HtFeedback *out)
{
    const uint8_t *data = frame->data;
    HtFeedback feedback;
    if (protocol == HT_PROTOCOL_GD) {
        if (frame->id != reply_id(GD_FLOAT, node) || frame->dlc_bytes != 20U ||
            data[0] != GD_STATUS) {
            return false;
        }
        feedback = (HtFeedback){
            .mode = data[1],
            .fault = data[2],
            .temperature_c = get_float(&data[3]),
            .position_turns = get_float(&data[7]),
            .velocity_rps = get_float(&data[11]),
            .reported_torque_nm = get_float(&data[15]),
        };
    } else {
        if (frame->id != reply_id(0, node) || frame->dlc_bytes != 24U ||
            data[0] != 0x21U || data[1] != 0x00U ||
            data[3] != 0x2FU || data[4] != 0x01U ||
            data[17] != 0x22U || data[18] != 0x0EU || data[2] == 0x80U ||
            data[19] == 0x80U) {
            return false;
        }
        feedback = (HtFeedback){
            .mode = data[2],
            .fault = data[20],
            .temperature_c = (float)(int8_t)data[19],
            .position_turns = get_float(&data[5]),
            .velocity_rps = get_float(&data[9]),
            .reported_torque_nm = get_float(&data[13]),
        };
    }
    if (!isfinite(feedback.position_turns) || !isfinite(feedback.velocity_rps) ||
        !isfinite(feedback.temperature_c) || !isfinite(feedback.reported_torque_nm)) {
        return false;
    }
    *out = feedback;
    return true;
}

bool ht_is_stopped(HtProtocol protocol, uint8_t mode)
{
    return mode == (protocol == HT_PROTOCOL_GD ? GD_STOP : LEGACY_STOP);
}

bool ht_is_current_mode(HtProtocol protocol, uint8_t mode)
{
    return mode == (protocol == HT_PROTOCOL_GD ? GD_CURRENT : LEGACY_CURRENT);
}
