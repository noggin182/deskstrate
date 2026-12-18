/*
 * The backplane: one shared UART between the brain (today: the core) and the host links.
 *
 * Wiring: the brain's TX goes to every host link's RX. Every host link's TX goes to the
 * brain's RX, open-drain, so an idle link lets go of the wire. No resistor: the internal
 * pull-ups (brain RX plus each link's TX) are enough at this speed on short wires. Plus a
 * common ground. 115200 baud, 8N1: the traffic is only kvm_proto state, so speed buys
 * nothing, and a full frame still takes only ~3 ms.
 *
 * The brain is the only one that starts a conversation. It sends a frame to one host
 * link (by address), and only that link answers, at once, with exactly one frame. A
 * frame to BP_ADDR_ALL gets no answer. So two links never talk at the same time.
 *
 * Frame: BP_SOF, addr, len, payload[len], crc8(addr, len, payload).
 *   brain -> link: addr = the link's host letter (kvm_proto's 'M', 'P') or BP_ADDR_ALL.
 *   link -> brain: addr = BP_REPLY(the link's host letter), i.e. lower case.
 * The payload is one kvm_proto message (a STATE, a REQUEST, a VOLUME) or nothing (a
 * poll, or a link with nothing to say), so both ends reuse kvm_encode/kvm_decode.
 */
#ifndef BACKPLANE_PROTO_H
#define BACKPLANE_PROTO_H

#include <stdint.h>

#define BP_BAUD         115200u
#define BP_SOF          0xA5u
#define BP_ADDR_ALL     '*'
#define BP_REPLY(addr)  ((uint8_t)((addr) | 0x20u)) /* 'M' -> 'm' */
#define BP_MAX_PAYLOAD  32u
#define BP_MAX_FRAME    (BP_MAX_PAYLOAD + 4u)
#define BP_REPLY_MS     10u /* the brain waits this long for an answer */

/* CRC-8, polynomial 0x07, init 0. */
static inline uint8_t bp_crc8(uint8_t crc, const uint8_t *p, unsigned n) {
    while (n--) {
        crc ^= *p++;
        for (int i = 0; i < 8; i++) crc = (uint8_t)((crc & 0x80u) ? ((unsigned)crc << 1) ^ 0x07u : (unsigned)crc << 1);
    }
    return crc;
}

/* Writes a frame to out (BP_MAX_FRAME bytes). Returns its length, 0 if len is too long. */
static inline unsigned bp_encode(uint8_t addr, const uint8_t *payload, unsigned len, uint8_t *out) {
    if (len > BP_MAX_PAYLOAD) return 0;
    out[0] = BP_SOF;
    out[1] = addr;
    out[2] = (uint8_t)len;
    for (unsigned i = 0; i < len; i++) out[3 + i] = payload[i];
    out[3 + len] = bp_crc8(0, out + 1, 2 + len);
    return 4 + len;
}

/* Byte-at-a-time frame parser. Zero it to start, and call bp_reset() whenever the line
 * has been idle between bytes (a frame is sent in one go), so a stray SOF can't swallow
 * the next real frame. */
typedef struct {
    uint8_t buf[BP_MAX_FRAME];
    uint8_t pos;
    uint32_t bad; /* frames dropped for a bad CRC or length */
} bp_parser_t;

/* Feeds one byte. Returns 1 when a whole, valid frame has arrived: then *addr, *payload
 * (into the parser's buffer, valid until the next call) and *len are set. */
static inline void bp_reset(bp_parser_t *p) { p->pos = 0; }

/* Addresses are '*' or a letter. */
static inline int bp_addr_ok(uint8_t a) {
    return a == BP_ADDR_ALL || (a >= 'A' && a <= 'Z') || (a >= 'a' && a <= 'z');
}

static inline int bp_feed(bp_parser_t *p, uint8_t byte, uint8_t *addr, const uint8_t **payload, unsigned *len) {
    if (p->pos == 0) {
        if (byte == BP_SOF) p->buf[p->pos++] = byte;
        return 0;
    }
    p->buf[p->pos++] = byte;
    if (p->pos == 2 && !bp_addr_ok(byte)) {
        p->pos = byte == BP_SOF ? 1 : 0;
        return 0;
    }
    if (p->pos == 3 && p->buf[2] > BP_MAX_PAYLOAD) {
        p->bad++;
        p->pos = 0;
        return 0;
    }
    if (p->pos < 3 || p->pos < 4u + p->buf[2]) return 0;
    const unsigned n = p->buf[2];
    p->pos = 0;
    if (bp_crc8(0, p->buf + 1, 2 + n) != p->buf[3 + n]) {
        p->bad++;
        return 0;
    }
    *addr = p->buf[1];
    *payload = p->buf + 3;
    *len = n;
    return 1;
}

#endif /* BACKPLANE_PROTO_H */
