// Tests for ds_hid.h (run in CI by .github/workflows/host.yml).
#include <cstdio>
#include <cstdlib>

#include "ds_hid.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); failures++; } } while (0)

static kvm_msg_t decode(const char *text, uint8_t type) {
    kvm_msg_t m;
    if (!kvm_decode(text, (int)strlen(text), type, &m)) { std::printf("bad test input %s\n", text); std::exit(2); }
    return m;
}

int main() {
    // Volume bytes.
    uint8_t f[KVM_LEVEL_LEN];
    CHECK(ds_vol_to_field(42, f) && memcmp(f, "42%", 3) == 0);
    CHECK(ds_vol_to_field(42 | DS_VOL_MUTED, f) && memcmp(f, "42/", 3) == 0);
    CHECK(ds_vol_to_field(100, f) && memcmp(f, "**%", 3) == 0);
    CHECK(ds_vol_to_field(0, f) && memcmp(f, "00%", 3) == 0);
    CHECK(ds_vol_to_field(DS_VOL_UNKNOWN, f) && memcmp(f, "---", 3) == 0);
    CHECK(!ds_vol_to_field(101, f));
    CHECK(ds_vol_from_field((const uint8_t *)"42/") == (42 | DS_VOL_MUTED));
    CHECK(ds_vol_from_field((const uint8_t *)"**%") == 100);
    CHECK(ds_vol_from_field((const uint8_t *)"---") == DS_VOL_UNKNOWN);

    // A STATE round trip through the report payload.
    kvm_msg_t s = decode("KS pmPM 42% 07/", KVM_STATE);
    uint8_t p[DS_HID_STATE_LEN];
    ds_hid_from_msg(&s, p);
    const uint8_t want[DS_HID_STATE_LEN] = {'p', 'm', 'P', 'M', 42, 7 | DS_VOL_MUTED};
    CHECK(memcmp(p, want, sizeof want) == 0);
    kvm_msg_t back;
    CHECK(ds_hid_to_msg(p, sizeof p, KVM_STATE, &back));
    uint8_t a[KVM_MAX_LEN], b[KVM_MAX_LEN];
    CHECK(kvm_encode(&s, a) == KVM_STATE_LEN && kvm_encode(&back, b) == KVM_STATE_LEN);
    CHECK(memcmp(a, b, KVM_STATE_LEN) == 0);

    // A REQUEST: '-' slots and an unknown PC volume.
    const uint8_t req[DS_HID_STATE_LEN] = {'-', '-', '-', '-', DS_VOL_UNKNOWN, 55};
    CHECK(ds_hid_to_msg(req, sizeof req, KVM_REQUEST, &back));
    CHECK(kvm_encode(&back, b) == KVM_STATE_LEN && memcmp(b, "KR ---- --- 55%", KVM_STATE_LEN) == 0);

    // Invalid: '-' isn't a STATE monitor byte, '^' isn't a REQUEST one, short payloads, bad volumes.
    const uint8_t bad1[DS_HID_STATE_LEN] = {'-', 'P', 'P', 'P', 0, 0};
    CHECK(!ds_hid_to_msg(bad1, sizeof bad1, KVM_STATE, &back));
    const uint8_t bad2[DS_HID_STATE_LEN] = {'^', '-', '-', '-', DS_VOL_UNKNOWN, DS_VOL_UNKNOWN};
    CHECK(!ds_hid_to_msg(bad2, sizeof bad2, KVM_REQUEST, &back));
    CHECK(!ds_hid_to_msg(want, 5, KVM_STATE, &back));
    const uint8_t bad3[DS_HID_STATE_LEN] = {'P', 'P', 'P', 'P', 101, 0};
    CHECK(!ds_hid_to_msg(bad3, sizeof bad3, KVM_STATE, &back));

    // IDENTIFY.
    uint8_t id[DS_HID_IDENTIFY_LEN];
    ds_hid_identify(0x01, "build-260.1", id);
    CHECK(id[0] == 1 && id[1] == DS_HID_PROTO && memcmp(id + 2, "build-260.1", 11) == 0 && id[13] == 0 && id[15] == 0);
    ds_hid_identify(0x02, "a-very-long-build-name", id);
    CHECK(memcmp(id + 2, "a-very-long-bu", 14) == 0);

    // UPDATE payloads.
    static uint8_t u[DS_HID_UPDATE_LEN];
    ds_upd_begin(u, 1234567);
    CHECK(u[0] == 'B' && ds_get32(u + 1) == 1234567);
    const uint8_t chunk[3] = {1, 2, 3};
    ds_upd_data(u, 4096, chunk, 3);
    CHECK(u[0] == 'D' && ds_get32(u + 1) == 4096 && (u[5] | u[6] << 8) == 3 && u[7] == 1 && u[9] == 3 && u[10] == 0);
    uint8_t st[DS_HID_UPDATE_STATUS_LEN];
    ds_upd_status(st, 'X', DS_UPD_WRONG_BOARD, 10, 20);
    CHECK(st[0] == 'X' && st[1] == DS_UPD_WRONG_BOARD && ds_get32(st + 2) == 10 && ds_get32(st + 6) == 20);
    CHECK(DS_HID_UPDATE_LEN == 1031);

    // The descriptor's sizes match the constants.
    const uint8_t desc[] = {DS_HID_VENDOR_DESC};
    CHECK(desc[0] == 0x06 && desc[sizeof desc - 1] == 0xC0);
    bool found = false;
    for (size_t i = 0; i + 2 < sizeof desc; i++) {
        if (desc[i] == 0x96 && (desc[i + 1] | desc[i + 2] << 8) == DS_HID_UPDATE_LEN) found = true;
    }
    CHECK(found);

    if (failures) { std::printf("%d failed\n", failures); return 1; }
    std::printf("ds_hid: all passed\n");
    return 0;
}
