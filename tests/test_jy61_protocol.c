/*
 * Protocol vectors are constructed from the WIT private protocol tables linked
 * by the official JY61P product page. They are synthetic field vectors, not
 * recorded telemetry from a physical module.
 */
#include "test_framework.h"
#include "jy61_protocol.h"
#include <math.h>

static void make_frame(uint8_t type, const int16_t values[4], uint8_t out[11])
{
    uint8_t sum = 0U;
    out[0] = 0x55U;
    out[1] = type;
    for (uint8_t i = 0U; i < 4U; ++i) {
        uint16_t u = (uint16_t)values[i];
        out[2U + (2U * i)] = (uint8_t)(u & 0xFFU);
        out[3U + (2U * i)] = (uint8_t)(u >> 8U);
    }
    for (uint8_t i = 0U; i < 10U; ++i) { sum = (uint8_t)(sum + out[i]); }
    out[10] = sum;
}

static void feed_array(Jy61_Parser_t *p, const uint8_t *data, size_t n,
                       Jy61_Frame_t *last, uint32_t *frames)
{
    for (size_t i = 0U; i < n; ++i) {
        Jy61_Frame_t f;
        if (Jy61_Parser_FeedByte(p, data[i], &f) == JY61_FEED_FRAME) {
            if (last != NULL) { *last = f; }
            if (frames != NULL) { ++*frames; }
        }
    }
}

static bool near(float a, float b)
{
    return fabsf(a - b) < 0.001f;
}

static void test_single_frame_units(void)
{
    Jy61_Parser_t p;
    Jy61_Frame_t f;
    int16_t accel[4] = {16384, -16384, 32767, 0};
    int16_t gyro[4] = {-32768, 32767, 16384, 0};
    int16_t angle[4] = {0, -32768, 32767, 0};
    uint8_t b[11];

    Jy61_Parser_Init(&p);
    make_frame(0x51U, accel, b);
    feed_array(&p, b, sizeof(b), &f, NULL);
    TEST_ASSERT_EQ_INT(f.kind, JY61_FRAME_ACCELERATION);
    TEST_ASSERT_EQ_INT(f.raw[0], 16384);
    TEST_ASSERT_EQ_INT(f.raw[1], -16384);
    TEST_ASSERT_EQ_INT(f.raw[2], 32767);
    TEST_ASSERT(near(f.value[0], 8.0f));
    TEST_ASSERT(near(f.value[1], -8.0f));
    TEST_ASSERT(near(f.value[2], 15.9995117f));

    make_frame(0x52U, gyro, b);
    feed_array(&p, b, sizeof(b), &f, NULL);
    TEST_ASSERT_EQ_INT(f.kind, JY61_FRAME_ANGULAR_VELOCITY);
    TEST_ASSERT_EQ_INT(f.raw[0], -32768);
    TEST_ASSERT(near(f.value[0], -2000.0f));
    TEST_ASSERT(near(f.value[2], 1000.0f));
    TEST_ASSERT(near(f.value[1], 1999.93896f));

    make_frame(0x53U, angle, b);
    feed_array(&p, b, sizeof(b), &f, NULL);
    TEST_ASSERT_EQ_INT(f.kind, JY61_FRAME_ANGLE);
    TEST_ASSERT(near(f.value[0], 0.0f));
    TEST_ASSERT(near(f.value[1], -180.0f));
    TEST_ASSERT(near(f.value[2], 179.9945f));
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 3U);
}

static void test_fragmented_and_back_to_back(void)
{
    Jy61_Parser_t p;
    Jy61_Frame_t f;
    int16_t a[4] = {100, 200, 300, 0};
    int16_t g[4] = {-1, -2, -3, 0};
    int16_t angle[4] = {1000, -1000, 2000, 0};
    uint8_t ba[11], bg[11], bt[11], stream[33];
    uint32_t count = 0U;

    make_frame(0x51U, a, ba);
    make_frame(0x52U, g, bg);
    make_frame(0x53U, angle, bt);
    memcpy(stream, ba, 11U);
    memcpy(&stream[11], bg, 11U);
    memcpy(&stream[22], bt, 11U);
    Jy61_Parser_Init(&p);
    for (uint8_t i = 0U; i < 10U; ++i) {
        TEST_ASSERT_EQ_INT(Jy61_Parser_FeedByte(&p, ba[i], &f), JY61_FEED_NONE);
    }
    TEST_ASSERT_EQ_INT(Jy61_Parser_FeedByte(&p, ba[10], &f), JY61_FEED_FRAME);
    TEST_ASSERT_EQ_INT(f.kind, JY61_FRAME_ACCELERATION);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 1U);

    /* Three complete frames arrive in one batch. */
    feed_array(&p, stream, sizeof(stream), &f, &count);
    TEST_ASSERT_EQ_INT(count, 3U);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 4U);
    TEST_ASSERT_EQ_INT(p.stats.checksum_errors, 0U);
}

static void test_checksum_noise_unsupported_and_resync(void)
{
    Jy61_Parser_t p;
    Jy61_Frame_t f;
    Jy61_FeedResult_e result;
    int16_t a[4] = {0x1234, -2, 0, 0};
    int16_t magnetic[4] = {1, 2, 3, 0};
    uint8_t good[11], bad[11], unsupported[11];
    uint8_t noise[] = {0x00, 0xFF, 0x12, 0x7E};

    make_frame(0x51U, a, good);
    make_frame(0x54U, magnetic, unsupported);
    make_frame(0x51U, a, bad);
    bad[10] = (uint8_t)(bad[10] + 1U);

    Jy61_Parser_Init(&p);
    feed_array(&p, noise, sizeof(noise), NULL, NULL);
    TEST_ASSERT_EQ_INT(p.stats.noise_bytes, sizeof(noise));
    for (uint8_t i = 0U; i < 11U; ++i) {
        result = Jy61_Parser_FeedByte(&p, bad[i], &f);
        TEST_ASSERT_EQ_INT(result, i == 10U ? JY61_FEED_CHECKSUM_ERROR : JY61_FEED_NONE);
    }
    TEST_ASSERT_EQ_INT(p.stats.checksum_errors, 1U);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 0U);
    feed_array(&p, unsupported, 11U, &f, NULL);
    TEST_ASSERT_EQ_INT(p.stats.unsupported_frames, 1U);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 0U);
    feed_array(&p, good, 11U, &f, NULL);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 1U);
    TEST_ASSERT_EQ_INT(f.raw[0], 0x1234);
    TEST_ASSERT_EQ_INT(f.raw[1], -2);
    TEST_ASSERT_EQ_INT(p.stats.checksum_errors, 1U);
}

static void test_truncated_dropped_and_embedded_header_resync(void)
{
    Jy61_Parser_t p;
    Jy61_Frame_t f;
    int16_t a[4] = {-1234, 2345, -32768, 0};
    uint8_t ba[11], bb[11];
    uint32_t count = 0U;

    make_frame(0x53U, a, ba);
    make_frame(0x51U, a, bb);
    Jy61_Parser_Init(&p);
    /* First frame loses its checksum. Its tenth byte is the next frame's header:
     * the parser reconsiders that suffix and accepts the following complete frame. */
    feed_array(&p, ba, 10U, NULL, NULL);
    feed_array(&p, bb, 11U, &f, &count);
    TEST_ASSERT_EQ_INT(count, 1U);
    TEST_ASSERT_EQ_INT(f.kind, JY61_FRAME_ACCELERATION);
    TEST_ASSERT_EQ_INT(p.stats.checksum_errors, 1U);
    TEST_ASSERT_EQ_INT(p.stats.resyncs, 1U);
    TEST_ASSERT_EQ_INT(p.stats.noise_bytes, 0U);

    /* Drop the header byte entirely; the next complete frame re-establishes sync. */
    Jy61_Parser_Init(&p);
    count = 0U;
    feed_array(&p, &ba[1], 10U, NULL, &count);
    TEST_ASSERT_EQ_INT(count, 0U);
    TEST_ASSERT(p.stats.noise_bytes > 0U);
    feed_array(&p, bb, 11U, &f, &count);
    TEST_ASSERT_EQ_INT(count, 1U);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 1U);
    TEST_ASSERT_EQ_INT(f.kind, JY61_FRAME_ACCELERATION);

    /* Adversarial noise containing 0x55/type-like bytes cannot lock the parser. */
    Jy61_Parser_Init(&p);
    count = 0U;
    {
        uint8_t garbage[27] = {
            0x55, 0x51, 0x00, 0x55, 0xAA, 0x55, 0x52, 0x01, 0x02,
            0x55, 0x55, 0x55, 0x53, 0xFF, 0x00, 0x7F, 0x55, 0x00,
            0x80, 0x01, 0x55, 0x59, 0x10, 0x20, 0x30, 0x40, 0x50
        };
        feed_array(&p, garbage, sizeof(garbage), NULL, NULL);
        feed_array(&p, bb, 11U, &f, &count);
        TEST_ASSERT_EQ_INT(count, 1U);
        TEST_ASSERT_EQ_INT(f.kind, JY61_FRAME_ACCELERATION);
        TEST_ASSERT(p.stats.checksum_errors > 0U);
    }
}

static void test_discard_partial_preserves_stats_and_blocks_cross_break_frame(void)
{
    Jy61_Parser_t p;
    Jy61_Frame_t f;
    int16_t a[4] = {16384, -16384, 32768 / 2, 0};
    uint8_t ba[11], bb[11];
    /*
     * Prefix 55 51 followed by the first 9 bytes of this valid 0x53 frame would
     * also have a valid checksum and look like an acceleration frame. The parser
     * must be explicitly cut at the loss boundary so it never forms that frame.
     */
    uint8_t angle_then_prefix_candidate[11] = {
        0x55, 0x53, 0x00, 0x20, 0x00, 0xE0, 0x00, 0x40, 0x8E, 0x00, 0x76
    };

    Jy61_Parser_Init(&p);
    make_frame(0x51U, a, ba);
    make_frame(0x51U, a, bb);
    feed_array(&p, ba, 10U, NULL, NULL);
    TEST_ASSERT_EQ_INT(p.count, 10U);
    TEST_ASSERT_EQ_INT(p.stats.checksum_errors, 0U);
    Jy61_Parser_DiscardPartial(&p);
    TEST_ASSERT_EQ_INT(p.count, 0U);
    TEST_ASSERT_EQ_INT(p.buffer[0], 0U);
    TEST_ASSERT_EQ_INT(p.buffer[10], 0U);
    /* The old tail cannot complete a frame; the next complete frame is intact. */
    feed_array(&p, &ba[10], 1U, &f, NULL);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 0U);
    TEST_ASSERT_EQ_INT(p.stats.checksum_errors, 0U);
    feed_array(&p, angle_then_prefix_candidate, 11U, &f, NULL);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 1U);
    TEST_ASSERT_EQ_INT(f.kind, JY61_FRAME_ANGLE);
    TEST_ASSERT(near(f.value[0], 45.0f));
    TEST_ASSERT(near(f.value[1], -45.0f));
    TEST_ASSERT(near(f.value[2], 90.0f));

    /* Cumulative parser stats are not reset by a stream-boundary discard. */
    feed_array(&p, ba, 11U, &f, NULL);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 2U);
    Jy61_Parser_DiscardPartial(&p);
    TEST_ASSERT_EQ_INT(p.count, 0U);
    TEST_ASSERT_EQ_INT(p.stats.supported_frames, 2U);
    TEST_ASSERT_EQ_INT(p.stats.checksum_errors, 0U);
    Jy61_Parser_DiscardPartial(NULL);
    Jy61_Parser_Init(NULL);
}

int main(void)
{
    test_single_frame_units();
    test_fragmented_and_back_to_back();
    test_checksum_noise_unsupported_and_resync();
    test_truncated_dropped_and_embedded_header_resync();
    test_discard_partial_preserves_stats_and_blocks_cross_break_frame();
    TEST_SUMMARY();
}
