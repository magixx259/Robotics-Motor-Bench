#ifndef HT_PROTOCOL_H
#define HT_PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

enum { HT_FIRST_NODE = 1, HT_LAST_NODE = 126, HT_MODEL_CAPACITY = 25, HT_GD_TRAJECTORY_MODE = 0x20 };

typedef enum {
    HT_PROTOCOL_UNKNOWN,
    HT_PROTOCOL_LEGACY,
    HT_PROTOCOL_GD,
} HtProtocol;

typedef struct {
    uint32_t id;
    uint8_t dlc_bytes;
    uint8_t data[64];
} HtFrame;

typedef struct {
    uint8_t major;
    uint8_t minor;
    uint8_t patch;
} HtVersion;

typedef struct {
    float position_turns;
    float velocity_rps;
    float reported_torque_nm;
    float temperature_c;
    uint8_t mode;
    uint8_t fault;
} HtFeedback;

HtFrame ht_read_version(HtProtocol protocol, uint8_t node);
HtFrame ht_read_model(uint8_t node);
HtFrame ht_read_feedback(HtProtocol protocol, uint8_t node);
HtFrame ht_stop(HtProtocol protocol, uint8_t node);
HtFrame ht_q_current(HtProtocol protocol, uint8_t node, float q_a);
HtFrame ht_gd_trajectory(uint8_t node, float target_turns, float speed_rps, float acceleration_rps2);
bool ht_parse_version(const HtFrame *frame, HtProtocol protocol, uint8_t node, HtVersion *out);
bool ht_parse_model(const HtFrame *frame, uint8_t node, char out[HT_MODEL_CAPACITY]);
bool ht_parse_feedback(const HtFrame *frame, HtProtocol protocol, uint8_t node, HtFeedback *out);
bool ht_is_stopped(HtProtocol protocol, uint8_t mode);
bool ht_is_current_mode(HtProtocol protocol, uint8_t mode);

#endif
