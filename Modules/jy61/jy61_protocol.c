#include "jy61_protocol.h"
#include <string.h>

#define JY61_TYPE_ACCELERATION     0x51U
#define JY61_TYPE_ANGULAR_VELOCITY 0x52U
#define JY61_TYPE_ANGLE            0x53U

void Jy61_Parser_Init(Jy61_Parser_t *parser)
{
    if (parser == NULL) { return; }
    memset(parser, 0, sizeof(*parser));
}

void Jy61_Parser_DiscardPartial(Jy61_Parser_t *parser)
{
    if (parser == NULL) { return; }
    memset(parser->buffer, 0, sizeof(parser->buffer));
    parser->count = 0U;
}

static int16_t decode_le16(const uint8_t *bytes)
{
    uint16_t raw = (uint16_t)bytes[0] | (uint16_t)((uint16_t)bytes[1] << 8U);
    return (int16_t)raw;
}

static Jy61_FrameKind_e kind_for_type(uint8_t type)
{
    switch (type) {
    case JY61_TYPE_ACCELERATION: return JY61_FRAME_ACCELERATION;
    case JY61_TYPE_ANGULAR_VELOCITY: return JY61_FRAME_ANGULAR_VELOCITY;
    case JY61_TYPE_ANGLE: return JY61_FRAME_ANGLE;
    default: return JY61_FRAME_NONE;
    }
}

static float scale_for_kind(Jy61_FrameKind_e kind)
{
    switch (kind) {
    case JY61_FRAME_ACCELERATION: return 16.0f;
    case JY61_FRAME_ANGULAR_VELOCITY: return 2000.0f;
    case JY61_FRAME_ANGLE: return 180.0f;
    default: return 0.0f;
    }
}

Jy61_FeedResult_e Jy61_Parser_FeedByte(
    Jy61_Parser_t *parser, uint8_t byte, Jy61_Frame_t *frame)
{
    uint8_t checksum = 0U;
    Jy61_FrameKind_e kind;
    float scale;

    if (parser == NULL) { return JY61_FEED_NONE; }
    if (parser->count == 0U) {
        if (byte != JY61_FRAME_HEADER) {
            ++parser->stats.noise_bytes;
            return JY61_FEED_NONE;
        }
        parser->buffer[0] = byte;
        parser->count = 1U;
        return JY61_FEED_NONE;
    }

    parser->buffer[parser->count++] = byte;
    if (parser->count != JY61_FRAME_LENGTH) { return JY61_FEED_NONE; }

    parser->count = 0U;
    for (uint8_t i = 0U; i < (JY61_FRAME_LENGTH - 1U); ++i) {
        checksum = (uint8_t)(checksum + parser->buffer[i]);
    }
    if (checksum != parser->buffer[JY61_FRAME_LENGTH - 1U]) {
        ++parser->stats.checksum_errors;
        /*
         * A dropped byte can expose a false header inside the rejected candidate.
         * Reconsider every collected suffix beginning at 0x55; at most one new
         * byte is fed per call, so this cannot create unbounded work or a loop.
         */
        for (uint8_t start = 1U; start < JY61_FRAME_LENGTH; ++start) {
            if (parser->buffer[start] == JY61_FRAME_HEADER) {
                uint8_t remaining = (uint8_t)(JY61_FRAME_LENGTH - start);
                memmove(parser->buffer, &parser->buffer[start], remaining);
                parser->count = remaining;
                ++parser->stats.resyncs;
                break;
            }
        }
        return JY61_FEED_CHECKSUM_ERROR;
    }

    kind = kind_for_type(parser->buffer[1]);
    if (kind == JY61_FRAME_NONE) {
        ++parser->stats.unsupported_frames;
        return JY61_FEED_UNSUPPORTED;
    }

    ++parser->stats.supported_frames;
    if (frame != NULL) {
        frame->kind = kind;
        frame->type = parser->buffer[1];
        scale = scale_for_kind(kind);
        for (uint8_t axis = 0U; axis < 3U; ++axis) {
            frame->raw[axis] = decode_le16(&parser->buffer[2U + (2U * axis)]);
            /* Signed int16 is promoted before the float division. */
            frame->value[axis] = ((float)frame->raw[axis] / 32768.0f) * scale;
        }
    }
    return JY61_FEED_FRAME;
}

const Jy61_ParserStats_t *Jy61_Parser_GetStats(const Jy61_Parser_t *parser)
{
    return parser == NULL ? NULL : &parser->stats;
}
