// The keyboard's VIA settings (keymap, encoders, macros) as one snapshot, the file a
// backup is saved in, and the rules for when to save one and when the keyboard looks
// wiped. Portable C++17, no OS calls: host/windows/via.cpp does the HID and the files.
// Tests: host/common/test_via_backup.cpp.
//
// A snapshot holds macro text, and one of Matt's macros types a password: nothing here or
// in its callers may print or log the bytes, only counts.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

struct via_snapshot {
    uint8_t layers = 0, rows = 0, cols = 0, encoders = 0;
    std::vector<uint8_t> keymap;    // layers*rows*cols keycodes, 2 bytes each, big-endian (VIA's get_buffer)
    std::vector<uint8_t> encoder;   // layers*encoders*2 keycodes (ccw, cw), 2 bytes each, big-endian
    std::vector<uint8_t> macros;    // VIA's whole macro buffer

    size_t keys() const { return keymap.size() / 2; }
    size_t encoder_slots() const { return encoder.size() / 2; }
    bool shape_ok() const {
        return keymap.size() == size_t(layers) * rows * cols * 2 && encoder.size() == size_t(layers) * encoders * 4;
    }
    bool same_shape(const via_snapshot &o) const {
        return layers == o.layers && rows == o.rows && cols == o.cols && encoders == o.encoders &&
               keymap.size() == o.keymap.size() && encoder.size() == o.encoder.size() &&
               macros.size() == o.macros.size();
    }
    bool operator==(const via_snapshot &o) const {
        return same_shape(o) && keymap == o.keymap && encoder == o.encoder && macros == o.macros;
    }
    bool operator!=(const via_snapshot &o) const { return !(*this == o); }
};

// VIA ends the macro buffer at the first unused byte, so an empty one is all zeros.
inline bool via_macros_empty(const via_snapshot &s) {
    for (uint8_t b : s.macros)
        if (b) return false;
    return true;
}

// The keyboard looks wiped (an EEPROM reset: Esc at power-up on old firmware, Fn+J+Z, or
// power lost while QMK rewrites its flash sector) when its macros are empty but the last
// backup's weren't. A reset also puts the keymap and encoders back to the firmware's
// defaults, but nothing here knows those, and an empty macro buffer is the part that hurts.
// The host only asks (it never restores on its own), so a deliberate "delete every macro"
// costs one No.
inline bool via_looks_wiped(const via_snapshot &now, const via_snapshot &last_backup) {
    return via_macros_empty(now) && !via_macros_empty(last_backup);
}

struct via_diff {
    size_t keys = 0, encoder_slots = 0;
    bool macros = false;
    bool any() const { return keys || encoder_slots || macros; }
};

// Counts only, for the log. Different shapes count as everything differing.
inline via_diff via_compare(const via_snapshot &a, const via_snapshot &b) {
    via_diff d;
    if (!a.same_shape(b)) {
        d.keys = a.keys() > b.keys() ? a.keys() : b.keys();
        d.encoder_slots = a.encoder_slots() > b.encoder_slots() ? a.encoder_slots() : b.encoder_slots();
        d.macros = true;
        return d;
    }
    for (size_t i = 0; i + 1 < a.keymap.size(); i += 2)
        if (a.keymap[i] != b.keymap[i] || a.keymap[i + 1] != b.keymap[i + 1]) d.keys++;
    for (size_t i = 0; i + 1 < a.encoder.size(); i += 2)
        if (a.encoder[i] != b.encoder[i] || a.encoder[i + 1] != b.encoder[i + 1]) d.encoder_slots++;
    d.macros = a.macros != b.macros;
    return d;
}

// ---- backup file -------------------------------------------------------------
// "DSVIA1\n", then layers, rows, cols, encoders (1 byte each), then the keymap, encoder
// and macro lengths (4 bytes each, little-endian), then those bytes in that order.

constexpr char kViaFileMagic[] = "DSVIA1\n";
constexpr size_t kViaFileMagicLen = sizeof kViaFileMagic - 1;

inline void via_put32(std::vector<uint8_t> &out, uint32_t v) {
    for (int i = 0; i < 4; i++) out.push_back(uint8_t(v >> (8 * i)));
}

inline std::vector<uint8_t> via_serialize(const via_snapshot &s) {
    std::vector<uint8_t> out(kViaFileMagic, kViaFileMagic + kViaFileMagicLen);
    out.push_back(s.layers);
    out.push_back(s.rows);
    out.push_back(s.cols);
    out.push_back(s.encoders);
    via_put32(out, uint32_t(s.keymap.size()));
    via_put32(out, uint32_t(s.encoder.size()));
    via_put32(out, uint32_t(s.macros.size()));
    out.insert(out.end(), s.keymap.begin(), s.keymap.end());
    out.insert(out.end(), s.encoder.begin(), s.encoder.end());
    out.insert(out.end(), s.macros.begin(), s.macros.end());
    return out;
}

inline bool via_parse(const uint8_t *p, size_t n, via_snapshot &s) {
    const size_t head = kViaFileMagicLen + 4 + 12;
    if (n < head || memcmp(p, kViaFileMagic, kViaFileMagicLen) != 0) return false;
    p += kViaFileMagicLen;
    via_snapshot r;
    r.layers = p[0];
    r.rows = p[1];
    r.cols = p[2];
    r.encoders = p[3];
    p += 4;
    uint32_t len[3];
    for (int k = 0; k < 3; k++, p += 4) len[k] = uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
    if (len[0] > 65536 || len[1] > 65536 || len[2] > 65536) return false;
    if (n != head + len[0] + len[1] + len[2]) return false;
    r.keymap.assign(p, p + len[0]);
    p += len[0];
    r.encoder.assign(p, p + len[1]);
    p += len[1];
    r.macros.assign(p, p + len[2]);
    if (!r.shape_ok()) return false;
    s = std::move(r);
    return true;
}
