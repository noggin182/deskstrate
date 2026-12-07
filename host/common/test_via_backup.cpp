/* Tests for via_backup.h. Run: c++ -std=c++17 -I host/common host/common/test_via_backup.cpp && ./a.out */
#include <stdio.h>

#include "via_backup.h"

static int failures = 0;
#define CHECK(cond)                                                                    \
    do {                                                                               \
        if (!(cond)) {                                                                 \
            fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #cond); \
            failures++;                                                                \
        }                                                                              \
    } while (0)

// The Q3 Max: 4 layers of 6x17, one knob, a 1694-byte macro buffer.
static via_snapshot q3(uint8_t fill_key, const char *macro) {
    via_snapshot s;
    s.layers = 4;
    s.rows = 6;
    s.cols = 17;
    s.encoders = 1;
    s.keymap.assign(4 * 6 * 17 * 2, fill_key);
    s.encoder.assign(4 * 1 * 4, 0x11);
    s.macros.assign(1694, 0);
    for (size_t i = 0; macro[i]; i++) s.macros[i] = uint8_t(macro[i]);
    return s;
}

static void test_shape(void) {
    via_snapshot s = q3(1, "");
    CHECK(s.shape_ok());
    CHECK(s.keys() == 408);
    CHECK(s.encoder_slots() == 8);
    s.keymap.pop_back();
    CHECK(!s.shape_ok());
}

static void test_wiped(void) {
    const via_snapshot good = q3(1, "hello");
    const via_snapshot wiped = q3(2, "");
    CHECK(via_macros_empty(wiped));
    CHECK(!via_macros_empty(good));
    CHECK(via_looks_wiped(wiped, good));
    CHECK(!via_looks_wiped(good, good));
    CHECK(!via_looks_wiped(wiped, wiped));      // never had macros: nothing to bring back
    CHECK(!via_looks_wiped(q3(1, "edited"), good));  // a VIA edit is just a change
}

static void test_compare(void) {
    const via_snapshot a = q3(1, "hello");
    via_snapshot b = a;
    CHECK(!via_compare(a, b).any());
    CHECK(a == b);
    b.keymap[0] = 9;    // key 0, high byte
    b.keymap[11] = 9;   // key 5, low byte
    b.encoder[3] = 0;   // slot 1
    via_diff d = via_compare(a, b);
    CHECK(d.keys == 2);
    CHECK(d.encoder_slots == 1);
    CHECK(!d.macros);
    b.macros[0] = 'j';
    CHECK(via_compare(a, b).macros);
    CHECK(a != b);

    via_snapshot other = a;
    other.layers = 3;
    other.keymap.resize(3 * 6 * 17 * 2);
    other.encoder.resize(3 * 4);
    d = via_compare(a, other);
    CHECK(d.keys == 408 && d.encoder_slots == 8 && d.macros);
}

static void test_file(void) {
    const via_snapshot a = q3(7, "macro text");
    const std::vector<uint8_t> f = via_serialize(a);
    via_snapshot b;
    CHECK(via_parse(f.data(), f.size(), b));
    CHECK(a == b);

    via_snapshot untouched = q3(3, "x");
    std::vector<uint8_t> bad = f;
    bad[0] = 'X';
    CHECK(!via_parse(bad.data(), bad.size(), untouched));
    bad = f;
    bad.pop_back();
    CHECK(!via_parse(bad.data(), bad.size(), untouched));
    bad = f;
    bad[kViaFileMagicLen] = 5;  // 5 layers but 4 layers' keys
    CHECK(!via_parse(bad.data(), bad.size(), untouched));
    CHECK(!via_parse(f.data(), 3, untouched));
    CHECK(untouched == q3(3, "x"));  // left alone on failure
}

int main(void) {
    test_shape();
    test_wiped();
    test_compare();
    test_file();
    if (failures) {
        fprintf(stderr, "%d failure(s)\n", failures);
        return 1;
    }
    printf("via_backup: all tests passed\n");
    return 0;
}
