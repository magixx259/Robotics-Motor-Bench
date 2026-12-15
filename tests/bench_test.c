#include "bench.h"
#include "board.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* The fixture supplies vendor-format bytes and checks the actual outgoing frames. */
enum { NODE = 7, SECOND_NODE = 126 };
static struct {
    HtProtocol protocol;
    HtFrame reply;
    uint32_t now;
    unsigned zero_writes;
    unsigned motion_writes;
    unsigned trajectory_writes;
    unsigned stop_writes;
    unsigned cancels;
    unsigned motion_last_ms;
    unsigned stop_ms;
    float max_q;
    float position;
    float speed;
    float temperature;
    uint8_t fault;
    uint8_t mode;
    bool key;
    bool wrong_model;
    bool second_node;
    bool drop_reply;
    bool drop_zero_reply;
    bool zero_reply_before_mode_change;
    bool ignore_first_stop;
    bool bad_bus;
    bool reject_motion;
    bool reject_stop;
} fixture;

static void encode_float(uint8_t *bytes, float value)
{
    memcpy(bytes, &value, sizeof(value)); /* Host test runs on little-endian Windows. */
}

static float decode_float(const uint8_t *bytes)
{
    float value;
    memcpy(&value, bytes, sizeof(value));
    return value;
}

static uint8_t stopped_mode(void)
{
    return fixture.protocol == HT_PROTOCOL_GD ? 0x01 : 0x00;
}

static uint8_t motor_node(void)
{
    return motor_profile.single_press_run ? HT_FIRST_NODE : NODE;
}

static void feedback(void)
{
    if (fixture.drop_reply) {
        return;
    }
    const uint32_t address = (uint32_t)motor_node() << 8;
    if (fixture.protocol == HT_PROTOCOL_GD) {
        fixture.reply = (HtFrame){.id = 0x30000U | address, .dlc_bytes = 20,
                                  .data = {0x0C, fixture.mode, fixture.fault}};
        encode_float(&fixture.reply.data[3], fixture.temperature);
        encode_float(&fixture.reply.data[7], fixture.position);
        encode_float(&fixture.reply.data[11], fixture.speed);
    } else {
        fixture.reply = (HtFrame){.id = address, .dlc_bytes = 24,
                                  .data = {0x21, 0x00, fixture.mode, 0x2F, 0x01}};
        encode_float(&fixture.reply.data[5], fixture.position);
        encode_float(&fixture.reply.data[9], fixture.speed);
        fixture.reply.data[17] = 0x22;
        fixture.reply.data[18] = 0x0E;
        fixture.reply.data[19] = (uint8_t)fixture.temperature;
        fixture.reply.data[20] = fixture.fault;
        memset(&fixture.reply.data[21], 0x50, 3);
    }
}

static bool current(float q, uint8_t mode)
{
    assert(fixture.key && bench_status.node == NODE && !signbit(q));
    assert(isfinite(q) && q <= motor_profile.q_limit_a);
    if (q == 0.0f) {
        ++fixture.zero_writes;
        if (fixture.drop_zero_reply) {
            return true;
        }
        if (fixture.zero_reply_before_mode_change) {
            feedback();
            fixture.mode = mode;
            return true;
        }
    } else {
        assert(bench_status.phase == BENCH_JOGGING && fixture.zero_writes != 0U);
        if (fixture.reject_motion) {
            return false;
        }
        ++fixture.motion_writes;
        fixture.max_q = fmaxf(fixture.max_q, q);
        fixture.motion_last_ms = fixture.now;
    }
    fixture.mode = mode;
    feedback();
    return true;
}

static bool coast(void)
{
    if (fixture.reject_stop) {
        return false;
    }
    ++fixture.stop_writes;
    fixture.stop_ms = fixture.now;
    if (fixture.ignore_first_stop && fixture.stop_writes == 1U) {
        feedback();
        return true;
    }
    fixture.mode = stopped_mode();
    fixture.speed = 0.0f;
    fixture.fault = 0;
    feedback();
    return true;
}

bool board_can_send(const HtFrame *frame)
{
    assert(fixture.reply.dlc_bytes == 0U);
    const uint8_t *data = frame->data;
    const uint8_t expected_node = motor_node();
    const uint32_t address = (uint32_t)expected_node << 8;
    if (bench_status.phase == BENCH_SCANNING) {
        const uint8_t node = (uint8_t)frame->id;
        assert(node >= 1 && node <= 126);
        if (frame->dlc_bytes == 2U) {
            assert(frame->id == (0x18000U | node) && data[0] == 0x00 && data[1] == 0x04);
            if (node == expected_node && fixture.protocol == HT_PROTOCOL_GD) {
                fixture.reply = (HtFrame){.id = 0x10000U | address, .dlc_bytes = 4,
                                          .data = {0x04, 0x04, 0x06, 0x00}};
            }
        } else {
            assert(frame->dlc_bytes == 3 && frame->id == (0x8000U | node));
            assert(data[0] == 0x15 && data[1] == 0xB5 && data[2] == 0x02);
            if ((node == expected_node && fixture.protocol == HT_PROTOCOL_LEGACY) ||
                (node == SECOND_NODE && fixture.second_node)) {
                fixture.reply = (HtFrame){.id = (uint32_t)node << 8,
                                          .dlc_bytes = 5, .data = {0x25, 0xB5, 0x02, 0x12, 0x30}};
            }
        }
        return true;
    }
    if (fixture.protocol == HT_PROTOCOL_GD) {
        if (frame->id == (0x18000U | expected_node)) {
            assert(frame->dlc_bytes == 2U && data[0] == 0 && data[1] == 0x07);
            const char *model = fixture.wrong_model ? "6036_02" : motor_profile.gd_short_model;
            fixture.reply = (HtFrame){.id = 0x10000U | address, .dlc_bytes = 12,
                                      .data = {0x07, (uint8_t)strlen(model)}};
            memcpy(&fixture.reply.data[2], model, strlen(model));
            return true;
        }
        assert(frame->id == (0x38000U | expected_node) && data[1] == 0x0C);
        if (data[0] == HT_GD_TRAJECTORY_MODE) {
            assert(motor_profile.single_press_run && fixture.key && bench_status.phase == BENCH_RUNNING);
            assert(frame->dlc_bytes == 16 && data[14] == 0 && data[15] == 0);
            assert(fabsf(decode_float(&data[2]) - fixture.position - 10.0f) < 0.001f);
            assert(fabsf(decode_float(&data[6]) * 60.0f - 20.0f) < 0.001f);
            assert(fabsf(decode_float(&data[10]) - 1.2f) < 0.001f);
            ++fixture.trajectory_writes;
            fixture.motion_last_ms = fixture.now;
            fixture.mode = HT_GD_TRAJECTORY_MODE;
            fixture.speed = 20.0f / 60.0f;
            feedback();
            return true;
        }
        if (data[0] == 0x1AU) {
            assert(frame->dlc_bytes == 12 && decode_float(&data[2]) == 0.0f);
            return current(decode_float(&data[6]), 0x1A);
        }
        assert(frame->dlc_bytes == 2 && (data[0] == 0x01 || data[0] == 0));
        if (data[0] == 0x01) {
            return coast();
        }
    } else {
        static const uint8_t query[] = {0x11, 0x00, 0x1F, 0x01, 0x12, 0x0E};
        assert(frame->id == 0x8007U);
        if (data[0] == 0x01) {
            assert(data[1] == 0);
            if (data[2] == 0x09) {
                assert(frame->dlc_bytes == 20 && data[3] == 0x0E && data[4] == 0x1C);
                assert(decode_float(&data[9]) == 0.0f && data[19] == 0x50);
                assert(memcmp(&data[13], query, sizeof(query)) == 0);
                return current(decode_float(&data[5]), 0x09);
            }
            assert(data[2] == 0 && frame->dlc_bytes == 12 && data[11] == 0x50);
            assert(memcmp(&data[3], query, sizeof(query)) == 0);
            return coast();
        }
        assert(frame->dlc_bytes == sizeof(query) && memcmp(data, query, sizeof(query)) == 0);
    }
    feedback();
    return true;
}

bool board_can_fault(void) { return fixture.bad_bus; }
void board_can_cancel(void) { ++fixture.cancels; }

static void advance(unsigned elapsed_ms)
{
    while (elapsed_ms-- != 0U) {
        ++fixture.now;
        if (fixture.mode == HT_GD_TRAJECTORY_MODE) {
            fixture.position += fixture.speed / 1000.0f;
        }
        if (fixture.reply.dlc_bytes != 0U) {
            bench_on_frame(&fixture.reply, fixture.now);
            fixture.reply.dlc_bytes = 0;
        }
        bench_tick(fixture.now, fixture.key);
    }
}

static void reset(HtProtocol protocol, bool held)
{
    memset(&fixture, 0, sizeof(fixture));
    fixture.protocol = protocol;
    fixture.key = held;
    fixture.mode = stopped_mode();
    fixture.temperature = 27.0f;
    fixture.position = 1.25f;
    bench_begin(0);
}

static void start_jog(HtProtocol protocol)
{
    reset(protocol, true);
    advance(3100);
    assert(bench_status.phase == BENCH_READY && bench_status.protocol == protocol);
    assert(fixture.zero_writes == 0 && fixture.motion_writes == 0);
    fixture.key = false;
    advance(35);
    fixture.key = true;
    advance(15);
    fixture.key = false;
    advance(35);
    assert(fixture.zero_writes == 0 && fixture.motion_writes == 0);
    fixture.key = true;
    advance(100);
    assert(bench_status.phase == BENCH_JOGGING && fixture.motion_writes > 0);
}

static void expect_stop(BenchReason reason, BenchPhase final_phase)
{
    advance(20);
    assert(bench_status.phase == final_phase && bench_status.reason == reason);
    assert(bench_status.stop_confirmed && fixture.cancels > 0 && fixture.stop_writes > 0);
    assert(bench_status.requested_q_a == 0.0f);
    const unsigned writes = fixture.motion_writes;
    fixture.key = false;
    advance(50);
    fixture.key = true;
    advance(1000);
    assert(fixture.motion_writes == writes);
}

static void test_protection(HtProtocol protocol)
{
    reset(protocol, false);
    advance(3100);
    fixture.drop_zero_reply = true;
    fixture.key = true;
    advance(150);
    assert(fixture.zero_writes == 1 && fixture.motion_writes == 0);
    expect_stop(BENCH_MODE, BENCH_LOCKED);

    start_jog(protocol);
    fixture.key = false;
    expect_stop(BENCH_KEY_RELEASED, BENCH_DONE);

    start_jog(protocol);
    advance(800);
    assert(fixture.max_q == motor_profile.q_limit_a);
    expect_stop(BENCH_TIME_LIMIT, BENCH_DONE);

    start_jog(protocol);
    fixture.speed = 0.13f;
    advance(20);
    expect_stop(BENCH_OVERSPEED, BENCH_LOCKED);

    start_jog(protocol);
    fixture.position += 0.06f;
    advance(20);
    expect_stop(BENCH_TRAVEL, BENCH_LOCKED);

    start_jog(protocol);
    fixture.temperature = 55.0f;
    advance(20);
    expect_stop(BENCH_TEMPERATURE, BENCH_LOCKED);

    start_jog(protocol);
    fixture.fault = 33;
    advance(20);
    expect_stop(BENCH_MOTOR_FAULT, BENCH_LOCKED);
    assert(bench_status.latched_motor_fault == 33);

    start_jog(protocol);
    fixture.reject_motion = true;
    expect_stop(BENCH_TX_FAILED, BENCH_LOCKED);

    start_jog(protocol);
    fixture.bad_bus = true;
    expect_stop(BENCH_CAN_FAULT, BENCH_LOCKED);

    start_jog(protocol);
    fixture.drop_reply = true;
    fixture.reject_stop = true;
    advance(70);
    assert(bench_status.phase == BENCH_STOPPING && bench_status.reason == BENCH_FEEDBACK_LOST);
    assert(fixture.now - fixture.motion_last_ms < 80);
    advance(500);
    assert(!bench_status.stop_confirmed && bench_status.stop_delayed);
    fixture.drop_reply = false;
    fixture.reject_stop = false;
    advance(50);
    expect_stop(BENCH_FEEDBACK_LOST, BENCH_LOCKED);
}

static void test_drive_handshake(void)
{
    reset(HT_PROTOCOL_GD, false);
    fixture.mode = 0x15; /* Observed before STOP on a GD 0.6.4 drive. */
    fixture.ignore_first_stop = true;
    advance(3100);
    assert(bench_status.phase == BENCH_READY && fixture.stop_writes == 2);

    fixture.zero_reply_before_mode_change = true;
    fixture.key = true;
    advance(27);
    assert(bench_status.phase == BENCH_ZERO_CURRENT && fixture.zero_writes == 1);
    assert(bench_status.feedback.mode == stopped_mode() && fixture.motion_writes == 0);
    advance(50);
    assert(bench_status.phase == BENCH_JOGGING && fixture.motion_writes > 0);
    fixture.key = false;
    expect_stop(BENCH_KEY_RELEASED, BENCH_DONE);
}

static void test_single_press_run(void)
{
    reset(HT_PROTOCOL_GD, true);
    fixture.mode = 0x15;
    fixture.ignore_first_stop = true;
    advance(1000);
    assert(bench_status.phase == BENCH_READY && fixture.stop_writes == 2);
    assert(fixture.trajectory_writes == 0);
    fixture.key = false;
    advance(40);
    fixture.key = true;
    advance(35);
    fixture.key = false;
    assert(bench_status.phase == BENCH_RUNNING && fixture.trajectory_writes == 1);
    const unsigned started_ms = fixture.motion_last_ms;

    advance(100);
    fixture.key = true;
    advance(35);
    fixture.key = false;
    advance(29999U - (fixture.now - started_ms));
    assert(bench_status.phase == BENCH_RUNNING && fixture.trajectory_writes == 1);
    advance(20);
    assert(bench_status.phase == BENCH_READY && bench_status.stop_confirmed);
    assert(bench_status.reason == BENCH_TIME_LIMIT && fixture.stop_ms - started_ms == 30000);
    assert(bench_status.peak_speed_rpm > 19.9f && bench_status.peak_travel_deg > 3500.0f);
    assert(fixture.zero_writes == 0 && fixture.motion_writes == 0);

    advance(40);
    fixture.key = true;
    advance(35);
    fixture.key = false;
    assert(bench_status.phase == BENCH_RUNNING && fixture.trajectory_writes == 2);
    fixture.drop_reply = true;
    advance(70);
    assert(bench_status.phase == BENCH_STOPPING && bench_status.reason == BENCH_FEEDBACK_LOST);
    fixture.drop_reply = false;
    advance(30);
    assert(bench_status.phase == BENCH_LOCKED && bench_status.stop_confirmed);
}

static void test_usb_capture(void)
{
    /* Node 1 replies captured from the 4530 through the USB-CAN module. */
    const HtFrame version_frame = {
        .id = 0x10100, .dlc_bytes = 4, .data = {0x04, 0x04, 0x06, 0x00},
    };
    const HtFrame model_frame = {
        .id = 0x10100, .dlc_bytes = 12, .data = {0x07, 7, '4', '5', '3', '0', '_', '0', '2'},
    };
    const HtFrame status_frame = {
        .id = 0x30100, .dlc_bytes = 20,
        .data = {0x0C, 0x15, 0x00, 0xD0, 0xA3, 0xCD, 0x41, 0x4E, 0x0D, 0x99,
                 0xBE, 0x0D, 0x36, 0x08, 0x3A, 0x8A, 0x17, 0x57, 0x3C, 0x00},
    };
    HtVersion version;
    char model[HT_MODEL_CAPACITY];
    HtFeedback status;
    assert(ht_parse_version(&version_frame, HT_PROTOCOL_GD, 1, &version));
    assert(version.major == 0 && version.minor == 6 && version.patch == 4);
    assert(ht_parse_model(&model_frame, 1, model) && strcmp(model, "4530_02") == 0);
    assert(ht_parse_feedback(&status_frame, HT_PROTOCOL_GD, 1, &status));
    assert(status.mode == 0x15 && status.fault == 0);
    assert(fabsf(status.position_turns + 0.2989f) < 0.001f);
}

int main(void)
{
    test_usb_capture();
    reset(HT_PROTOCOL_UNKNOWN, true);
    advance(3500);
    assert(bench_status.phase == BENCH_LOCKED && bench_status.reason == BENCH_NO_NODE);
    assert(fixture.zero_writes == 0 && fixture.motion_writes == 0 && fixture.stop_writes == 0);

    fixture.protocol = HT_PROTOCOL_GD;
    fixture.mode = stopped_mode();
    advance(1700);
    assert(bench_status.phase == BENCH_LOCKED && bench_status.reason == BENCH_NO_NODE);
    fixture.key = false;
    advance(3200);
    assert(bench_status.phase == BENCH_READY && bench_status.node == motor_node());
    assert(bench_status.version.major == 0 && bench_status.version.minor == 6 &&
           bench_status.version.patch == 4);
    assert(fixture.zero_writes == 0 && fixture.motion_writes == 0);

    reset(HT_PROTOCOL_GD, false);
    fixture.wrong_model = true;
    advance(3500);
    assert(bench_status.phase == BENCH_LOCKED && bench_status.reason == BENCH_WRONG_MODEL);
    assert(fixture.zero_writes == 0 && fixture.motion_writes == 0);

    if (motor_profile.single_press_run) {
        test_single_press_run();
    } else {
        reset(HT_PROTOCOL_GD, true);
        fixture.second_node = true;
        advance(3500);
        assert(bench_status.phase == BENCH_LOCKED && bench_status.reason == BENCH_MULTIPLE_REPLIES);
        assert(fixture.zero_writes == 0 && fixture.motion_writes == 0);

        test_protection(HT_PROTOCOL_LEGACY);
        test_protection(HT_PROTOCOL_GD);
        test_drive_handshake();
    }
    printf("%s: protocol, discovery, drive handshake and stop tests passed\n", motor_profile.model);
    return 0;
}
