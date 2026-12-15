#ifndef HTDW_BENCH_H
#define HTDW_BENCH_H

#include "ht_protocol.h"

typedef struct {
    const char *model;
    const char *gd_short_model;
    float q_limit_a;
    bool single_press_run;
} BenchProfile;

extern const BenchProfile motor_profile;

typedef enum {
    BENCH_SCANNING,
    BENCH_CHECKING,
    BENCH_READY,
    BENCH_ZERO_CURRENT,
    BENCH_JOGGING,
    BENCH_STOPPING,
    BENCH_DONE,
    BENCH_LOCKED,
    BENCH_RUNNING,
} BenchPhase;

typedef enum {
    BENCH_REASON_NONE,
    BENCH_KEY_RELEASED,
    BENCH_TIME_LIMIT,
    BENCH_NO_NODE,
    BENCH_MULTIPLE_REPLIES,
    BENCH_WRONG_MODEL,
    BENCH_FEEDBACK_LOST,
    BENCH_MOTOR_FAULT,
    BENCH_TEMPERATURE,
    BENCH_MODE,
    BENCH_OVERSPEED,
    BENCH_TRAVEL,
    BENCH_CAN_FAULT,
    BENCH_TX_FAILED,
    BENCH_CONFIG,
} BenchReason;

typedef struct {
    BenchPhase phase;
    BenchReason reason;
    HtProtocol protocol;
    uint8_t node;
    HtVersion version;
    char reported_model[HT_MODEL_CAPACITY];
    HtFeedback feedback;
    uint32_t feedback_count;
    uint32_t last_feedback_ms;
    uint8_t latched_motor_fault;
    bool stop_confirmed;
    bool stop_delayed;
    float requested_q_a;
    float peak_speed_rpm;
    float peak_travel_deg;
} BenchStatus;

extern volatile BenchStatus bench_status;

void bench_begin(uint32_t now);
void bench_on_frame(const HtFrame *frame, uint32_t now);
void bench_tick(uint32_t now, bool key_down);

#endif
