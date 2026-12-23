/**
 * @file    jy61_protocol.h
 * @brief   JY61P / WIT private-standard binary byte-stream parser.
 *          Pure C: no HAL, no clock, no allocation. All input is untrusted.
 */
#ifndef JY61_PROTOCOL_H
#define JY61_PROTOCOL_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define JY61_FRAME_LENGTH 11U
#define JY61_FRAME_HEADER 0x55U

typedef enum {
    JY61_FRAME_NONE = 0,
    JY61_FRAME_ACCELERATION,
    JY61_FRAME_ANGULAR_VELOCITY,
    JY61_FRAME_ANGLE
} Jy61_FrameKind_e;

typedef enum {
    JY61_FEED_NONE = 0,
    JY61_FEED_FRAME,
    JY61_FEED_UNSUPPORTED,
    JY61_FEED_CHECKSUM_ERROR
} Jy61_FeedResult_e;

typedef struct {
    uint32_t supported_frames;
    uint32_t unsupported_frames;
    uint32_t checksum_errors;
    uint32_t noise_bytes;
    uint32_t resyncs;
} Jy61_ParserStats_t;

typedef struct {
    uint8_t buffer[JY61_FRAME_LENGTH];
    uint8_t count;
    Jy61_ParserStats_t stats;
} Jy61_Parser_t;

typedef struct {
    Jy61_FrameKind_e kind;
    uint8_t type;
    int16_t raw[3];
    /**
     * Engineering values selected by kind:
     * acceleration in g, angular velocity in deg/s, angle in degrees.
     */
    float value[3];
} Jy61_Frame_t;

void Jy61_Parser_Init(Jy61_Parser_t *parser);

/**
 * Discard only an incomplete stream candidate after an upstream data-loss
 * boundary. Statistics remain cumulative. Safe with NULL; does not emit data.
 */
void Jy61_Parser_DiscardPartial(Jy61_Parser_t *parser);

/**
 * Feed one byte. A valid supported frame updates frame and returns JY61_FEED_FRAME.
 * Other return values leave frame untouched. A bad checksum never locks the parser:
 * bytes already collected after a possible embedded header are reconsidered.
 */
Jy61_FeedResult_e Jy61_Parser_FeedByte(
    Jy61_Parser_t *parser, uint8_t byte, Jy61_Frame_t *frame);

const Jy61_ParserStats_t *Jy61_Parser_GetStats(const Jy61_Parser_t *parser);

#ifdef __cplusplus
}
#endif

#endif /* JY61_PROTOCOL_H */
