#include "bench.h"
#include "board.h"

#include <math.h>
#include <string.h>

enum {
    BOOT_SETTLE_MS = 350,
    PROBE_INTERVAL_MS = 8,
    SCAN_RETRY_MS = 1000,
    CHECK_TIMEOUT_MS = 850,
    IDLE_POLL_MS = 20,
    COMMAND_PERIOD_MS = 10,
    FEEDBACK_TIMEOUT_MS = 55,
    KEY_DEBOUNCE_MS = 25,
    ZERO_TIMEOUT_MS = 90,
    RAMP_MS = 200,
    JOG_MS = 800,
    RUN_MS = 30000,
    RUN_MODE_TIMEOUT_MS = 250,
    STOP_WARN_MS = 350,
};

static const float jog_rps = 0.05f;           /* 3 rpm at the output shaft */
static const float overspeed_rps = 0.12f;     /* 7.2 rpm */
static const float stationary_rps = 0.01f;    /* 0.6 rpm */
static const float max_travel_turns = 0.05f;  /* 18 degrees */
static const float max_temperature_c = 55.0f;
static const float run_rps = 20.0f / 60.0f;
static const float run_acceleration_rps2 = 1.2f;
static const float run_turns = 10.0f;
static const float run_overspeed_rps = 28.0f / 60.0f;

volatile BenchStatus bench_status;

static struct {
    uint32_t phase_ms;
    uint32_t last_tx_ms;
    uint32_t key_changed_ms;
    uint32_t phase_feedback_count;
    uint16_t next_probe;
    uint8_t probe_node;
    HtProtocol probe_protocol;
    bool key_down;
    bool saw_key_release;
    bool gd_model_ok;
    bool stop_sent;
    float starting_turns;
} test;

static void set_phase(BenchPhase phase, uint32_t now)
{
    test.phase_ms = now;
    test.phase_feedback_count = bench_status.feedback_count;
    bench_status.phase = phase;
}

static void lock(BenchReason reason, uint32_t now)
{
    bench_status.reason = reason;
    set_phase(BENCH_LOCKED, now);
}

static void ready(uint32_t now)
{
    test.saw_key_release = false;
    test.key_changed_ms = now;
    set_phase(BENCH_READY, now);
}

static bool send(HtFrame frame, uint32_t now)
{
    test.last_tx_ms = now;
    return board_can_send(&frame);
}

void bench_begin(uint32_t now)
{
    memset(&test, 0, sizeof(test));
    bench_status = (BenchStatus){0};
    set_phase(BENCH_SCANNING, now);
    test.last_tx_ms = now;
    if (!motor_profile.single_press_run &&
        !(motor_profile.q_limit_a > 0.0f && motor_profile.q_limit_a <= 0.30f)) {
        lock(BENCH_CONFIG, now);
    }
}

static bool gd_model_matches(const char *model)
{
    /* The GD SDK gives compact identifiers such as "5036_02". */
    return strcmp(model, motor_profile.gd_short_model) == 0 ||
           strcmp(model, motor_profile.model) == 0;
}

void bench_on_frame(const HtFrame *frame, uint32_t now)
{
    if (bench_status.phase == BENCH_SCANNING) {
        HtVersion version;
        if (test.probe_node == 0U ||
            !ht_parse_version(frame, test.probe_protocol, test.probe_node, &version)) {
            return;
        }
        if (bench_status.node != 0U &&
            (bench_status.node != test.probe_node || bench_status.protocol != test.probe_protocol)) {
            lock(BENCH_MULTIPLE_REPLIES, now);
            return;
        }
        bench_status.node = test.probe_node;
        bench_status.protocol = test.probe_protocol;
        bench_status.version = version;
        return;
    }
    if (bench_status.phase == BENCH_LOCKED || bench_status.phase == BENCH_DONE) {
        return;
    }

    if (bench_status.protocol == HT_PROTOCOL_GD && bench_status.phase == BENCH_CHECKING &&
        !test.gd_model_ok) {
        char model[HT_MODEL_CAPACITY];
        if (ht_parse_model(frame, bench_status.node, model)) {
            for (size_t i = 0; i < HT_MODEL_CAPACITY; ++i) {
                bench_status.reported_model[i] = model[i];
            }
            test.gd_model_ok = gd_model_matches(model);
            if (!test.gd_model_ok) {
                lock(BENCH_WRONG_MODEL, now);
            }
        }
        return;
    }

    HtFeedback feedback;
    if (ht_parse_feedback(frame, bench_status.protocol, bench_status.node, &feedback)) {
        bench_status.feedback = feedback;
        bench_status.last_feedback_ms = now;
        ++bench_status.feedback_count;
        if (feedback.fault != 0U && bench_status.latched_motor_fault == 0U) {
            bench_status.latched_motor_fault = feedback.fault;
        }
    }
}

static void scan(uint32_t now)
{
    if (now - test.phase_ms < BOOT_SETTLE_MS || now - test.last_tx_ms < PROBE_INTERVAL_MS) {
        return;
    }
    /* The 4530 setup uses the GD drive confirmed at node 1. */
    const unsigned probe_count = motor_profile.single_press_run ? 1U : 2U * HT_LAST_NODE;
    if (test.next_probe == probe_count) {
        if (bench_status.node == 0U) {
            lock(BENCH_NO_NODE, now);
        } else {
            set_phase(BENCH_CHECKING, now);
        }
        return;
    }
    const HtProtocol protocol = (test.next_probe % 2U == 0U) ? HT_PROTOCOL_GD : HT_PROTOCOL_LEGACY;
    const uint8_t node = (uint8_t)(test.next_probe / 2U + HT_FIRST_NODE);
    test.probe_node = 0U;
    if (send(ht_read_version(protocol, node), now)) {
        test.probe_node = node;
        test.probe_protocol = protocol;
    } else {
        board_can_cancel();
    }
    ++test.next_probe;
}

static BenchReason read_protection(uint32_t now)
{
    if (board_can_fault()) {
        return BENCH_CAN_FAULT;
    }
    if (bench_status.feedback_count == 0U || now - bench_status.last_feedback_ms > FEEDBACK_TIMEOUT_MS) {
        return BENCH_FEEDBACK_LOST;
    }
    if (bench_status.latched_motor_fault != 0U) {
        return BENCH_MOTOR_FAULT;
    }
    if (bench_status.feedback.temperature_c >= max_temperature_c ||
        bench_status.feedback.temperature_c < -35.0f) {
        return BENCH_TEMPERATURE;
    }
    return BENCH_REASON_NONE;
}

static void transmit_stop(uint32_t now)
{
    const HtFrame frame = ht_stop(bench_status.protocol, bench_status.node);
    if (send(frame, now) && !test.stop_sent) {
        test.stop_sent = true;
        test.phase_feedback_count = bench_status.feedback_count;
    }
}

static void begin_stop(BenchReason reason, uint32_t now)
{
    board_can_cancel();
    bench_status.requested_q_a = 0.0f;
    bench_status.reason = reason;
    bench_status.stop_confirmed = false;
    test.stop_sent = false;
    set_phase(BENCH_STOPPING, now);
    transmit_stop(now);
}

static void check_drive(uint32_t now)
{
    const HtProtocol protocol = bench_status.protocol;
    const uint8_t node = bench_status.node;
    const bool need_model = protocol == HT_PROTOCOL_GD && !test.gd_model_ok;
    const bool has_feedback = bench_status.feedback_count != 0U;
    if (now - test.phase_ms >= CHECK_TIMEOUT_MS) {
        lock(has_feedback ? BENCH_MODE : BENCH_FEEDBACK_LOST, now);
        return;
    }
    const bool stopped = has_feedback && ht_is_stopped(protocol, bench_status.feedback.mode);
    if (has_feedback) {
        const BenchReason reason = read_protection(now);
        if (reason != BENCH_REASON_NONE) {
            lock(reason, now);
            return;
        }
        if (stopped && fabsf(bench_status.feedback.velocity_rps) <= stationary_rps) {
            ready(now);
            return;
        }
    }
    if (now - test.last_tx_ms >= IDLE_POLL_MS) {
        if (has_feedback && !stopped) {
            /* A controller reset can leave the drive in its previous mode. */
            transmit_stop(now);
        } else {
            const HtFrame frame = need_model ? ht_read_model(node) : ht_read_feedback(protocol, node);
            (void)send(frame, now);
        }
    }
}

static void start_run(uint32_t now)
{
    const float target_turns = test.starting_turns + run_turns;
    if (!isfinite(target_turns) || fabsf(target_turns - test.starting_turns - run_turns) > 0.002f) {
        lock(BENCH_CONFIG, now);
        return;
    }

    bench_status.reason = BENCH_REASON_NONE;
    bench_status.stop_confirmed = false;
    bench_status.peak_speed_rpm = 0.0f;
    bench_status.peak_travel_deg = 0.0f;
    set_phase(BENCH_RUNNING, now);
    if (!send(ht_gd_trajectory(bench_status.node, target_turns, run_rps, run_acceleration_rps2), now)) {
        begin_stop(BENCH_TX_FAILED, now);
    }
}

static void wait_for_key(uint32_t now)
{
    const BenchReason reason = read_protection(now);
    if (reason != BENCH_REASON_NONE) {
        lock(reason, now);
        return;
    }
    if (!ht_is_stopped(bench_status.protocol, bench_status.feedback.mode) ||
        fabsf(bench_status.feedback.velocity_rps) > stationary_rps) {
        lock(BENCH_MODE, now);
        return;
    }
    const bool key_stable = now - test.key_changed_ms >= KEY_DEBOUNCE_MS;
    if (key_stable && !test.key_down) {
        test.saw_key_release = true;
    }
    if (key_stable && test.key_down && test.saw_key_release) {
        test.starting_turns = bench_status.feedback.position_turns;
        if (motor_profile.single_press_run) {
            start_run(now);
            return;
        }
        set_phase(BENCH_ZERO_CURRENT, now);
        if (!send(ht_q_current(bench_status.protocol, bench_status.node, 0.0f), now)) {
            begin_stop(BENCH_TX_FAILED, now);
        }
        return;
    }
    if (now - test.last_tx_ms >= IDLE_POLL_MS &&
        !send(ht_read_feedback(bench_status.protocol, bench_status.node), now)) {
        lock(BENCH_TX_FAILED, now);
    }
}

static void record_motion(float speed_abs, float travel_abs)
{
    bench_status.peak_speed_rpm = fmaxf(bench_status.peak_speed_rpm, speed_abs * 60.0f);
    bench_status.peak_travel_deg = fmaxf(bench_status.peak_travel_deg, travel_abs * 360.0f);
}

static void run(uint32_t now)
{
    const BenchReason problem = read_protection(now);
    if (problem != BENCH_REASON_NONE) {
        begin_stop(problem, now);
        return;
    }

    const float speed = fabsf(bench_status.feedback.velocity_rps);
    const float travel = bench_status.feedback.position_turns - test.starting_turns;
    record_motion(speed, fabsf(travel));
    const uint32_t elapsed = now - test.phase_ms;
    if (speed >= run_overspeed_rps) {
        begin_stop(BENCH_OVERSPEED, now);
    } else if (travel < -0.04f || travel > run_turns + 0.25f) {
        begin_stop(BENCH_TRAVEL, now);
    } else if (elapsed >= RUN_MS) {
        begin_stop(BENCH_TIME_LIMIT, now);
    } else if (elapsed >= RUN_MODE_TIMEOUT_MS &&
               bench_status.feedback.mode != HT_GD_TRAJECTORY_MODE) {
        begin_stop(BENCH_MODE, now);
    } else if (now - test.last_tx_ms >= IDLE_POLL_MS &&
               !send(ht_read_feedback(HT_PROTOCOL_GD, bench_status.node), now)) {
        begin_stop(BENCH_TX_FAILED, now);
    }
}

static void jog(uint32_t now)
{
    if (!test.key_down) {
        begin_stop(BENCH_KEY_RELEASED, now);
        return;
    }
    const BenchReason reason = read_protection(now);
    if (reason != BENCH_REASON_NONE) {
        begin_stop(reason, now);
        return;
    }

    const float speed = bench_status.feedback.velocity_rps;
    const float travel = fabsf(bench_status.feedback.position_turns - test.starting_turns);
    const float speed_abs = fabsf(speed);
    record_motion(speed_abs, travel);
    if (speed_abs >= overspeed_rps || travel >= max_travel_turns) {
        begin_stop(speed_abs >= overspeed_rps ? BENCH_OVERSPEED : BENCH_TRAVEL, now);
        return;
    }

    const uint32_t elapsed = now - test.phase_ms;
    const bool in_q_mode = ht_is_current_mode(bench_status.protocol, bench_status.feedback.mode);
    if (bench_status.phase == BENCH_ZERO_CURRENT) {
        if (bench_status.feedback_count != test.phase_feedback_count && in_q_mode &&
            speed_abs <= stationary_rps && travel <= 0.003f) {
            set_phase(BENCH_JOGGING, now);
        } else if (elapsed >= ZERO_TIMEOUT_MS) {
            begin_stop(BENCH_MODE, now);
        } else if (now - test.last_tx_ms >= COMMAND_PERIOD_MS) {
            /* The command reply can precede the drive's mode transition. */
            if (!send(ht_read_feedback(bench_status.protocol, bench_status.node), now)) {
                begin_stop(BENCH_TX_FAILED, now);
            }
        }
        return;
    }
    if (!in_q_mode) {
        begin_stop(BENCH_MODE, now);
        return;
    }
    if (elapsed >= JOG_MS) {
        begin_stop(BENCH_TIME_LIMIT, now);
        return;
    }
    if (now - test.last_tx_ms >= COMMAND_PERIOD_MS) {
        const float requested_rps = jog_rps * fminf(1.0f, (float)elapsed / RAMP_MS);
        const float effort = fminf(1.0f, fmaxf(0.0f, (requested_rps - speed) / jog_rps));
        const float q_a = motor_profile.q_limit_a * effort;
        if (!send(ht_q_current(bench_status.protocol, bench_status.node, q_a), now)) {
            begin_stop(BENCH_TX_FAILED, now);
            return;
        }
        bench_status.requested_q_a = q_a;
    }
}

static void wait_for_stop(uint32_t now)
{
    if (now - test.phase_ms >= STOP_WARN_MS) {
        bench_status.stop_delayed = true;
    }
    if (test.stop_sent && bench_status.feedback_count != test.phase_feedback_count &&
        now - bench_status.last_feedback_ms <= FEEDBACK_TIMEOUT_MS &&
        ht_is_stopped(bench_status.protocol, bench_status.feedback.mode) &&
        fabsf(bench_status.feedback.velocity_rps) <= stationary_rps) {
        bench_status.stop_confirmed = true;
        const bool normal = bench_status.reason == BENCH_KEY_RELEASED ||
                            bench_status.reason == BENCH_TIME_LIMIT;
        if (!normal || bench_status.stop_delayed || bench_status.latched_motor_fault != 0U) {
            set_phase(BENCH_LOCKED, now);
        } else if (motor_profile.single_press_run) {
            ready(now);
        } else {
            set_phase(BENCH_DONE, now);
        }
        return;
    }
    const uint32_t interval = bench_status.stop_delayed ? 50U : COMMAND_PERIOD_MS;
    if (now - test.last_tx_ms >= interval) {
        transmit_stop(now);
    }
}

void bench_tick(uint32_t now, bool key_down)
{
    if (key_down != test.key_down) {
        test.key_down = key_down;
        test.key_changed_ms = now;
    }
    switch (bench_status.phase) {
    case BENCH_SCANNING: scan(now); break;
    case BENCH_CHECKING: check_drive(now); break;
    case BENCH_READY: wait_for_key(now); break;
    case BENCH_RUNNING: run(now); break;
    case BENCH_ZERO_CURRENT:
    case BENCH_JOGGING: jog(now); break;
    case BENCH_STOPPING: wait_for_stop(now); break;
    case BENCH_DONE: break;
    case BENCH_LOCKED:
        if (bench_status.reason == BENCH_NO_NODE && !key_down &&
            now - test.phase_ms >= SCAN_RETRY_MS) {
            bench_begin(now);
        }
        break;
    }
}
