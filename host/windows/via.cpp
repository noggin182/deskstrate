#include "via.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <aclapi.h>
#include <sddl.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <hidpi.h>
#include <wtsapi32.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "log.h"
#include "via_backup.h"

namespace via {
namespace {

// The Deskstrate Q3 Max (UK ISO, knob): firmware/keyboard/via/q3_max_iso_encoder_deskstrate.json.
// VIA can't report the matrix or the number of knobs, so they're fixed here.
constexpr USHORT kVid = 0x3434, kPid = 0x0831;
constexpr USHORT kUsagePage = 0xFF60, kUsage = 0x61;  // QMK raw HID
constexpr uint8_t kRows = 6, kCols = 17, kEncoders = 1;

constexpr DWORD kPollMs = 5000;                // look for the keyboard
constexpr DWORD kSettleMs = 3000;              // after it appears (KVM switch, plug-in)
constexpr DWORD kPeriodMs = 15 * 60 * 1000;    // while it stays
constexpr DWORD kRetryMs = 60 * 1000;          // after a failed read or restore
constexpr size_t kKeep = 20;                   // backups kept

// VIA protocol (quantum/via.h)
enum : uint8_t {
    ID_GET_PROTOCOL_VERSION = 0x01,
    ID_MACRO_GET_BUFFER_SIZE = 0x0D,
    ID_MACRO_GET_BUFFER = 0x0E,
    ID_MACRO_SET_BUFFER = 0x0F,
    ID_KEYMAP_GET_LAYER_COUNT = 0x11,
    ID_KEYMAP_GET_BUFFER = 0x12,
    ID_KEYMAP_SET_BUFFER = 0x13,
    ID_KEYMAP_GET_ENCODER = 0x14,
    ID_KEYMAP_SET_ENCODER = 0x15,
};
constexpr size_t kReport = 32;
constexpr size_t kChunk = kReport - 4;  // id, offset hi, offset lo, size, data

std::wstring g_dir;
bool g_locked = false;
HANDLE g_thread = nullptr;
HANDLE g_stop = nullptr;

// ---- HID -------------------------------------------------------------------

std::wstring find_keyboard() {
    GUID hid;
    HidD_GetHidGuid(&hid);
    HDEVINFO set = SetupDiGetClassDevsW(&hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return {};
    std::wstring found;
    SP_DEVICE_INTERFACE_DATA ifd = {sizeof ifd};
    for (DWORD i = 0; found.empty() && SetupDiEnumDeviceInterfaces(set, nullptr, &hid, i, &ifd); i++) {
        DWORD need = 0;
        SetupDiGetDeviceInterfaceDetailW(set, &ifd, nullptr, 0, &need, nullptr);
        if (!need) continue;
        std::vector<uint8_t> buf(need);
        auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(buf.data());
        detail->cbSize = sizeof *detail;
        if (!SetupDiGetDeviceInterfaceDetailW(set, &ifd, detail, need, nullptr, nullptr)) continue;
        HANDLE h = CreateFileW(detail->DevicePath, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES attr = {sizeof attr};
        PHIDP_PREPARSED_DATA pp = nullptr;
        if (HidD_GetAttributes(h, &attr) && attr.VendorID == kVid && attr.ProductID == kPid && HidD_GetPreparsedData(h, &pp)) {
            HIDP_CAPS caps;
            if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS && caps.UsagePage == kUsagePage && caps.Usage == kUsage) {
                found = detail->DevicePath;
            }
            HidD_FreePreparsedData(pp);
        }
        CloseHandle(h);
    }
    SetupDiDestroyDeviceInfoList(set);
    return found;
}

class Hid {
public:
    explicit Hid(const std::wstring &path) {
        h_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                         OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
        ev_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    }
    ~Hid() {
        if (h_ != INVALID_HANDLE_VALUE) CloseHandle(h_);
        if (ev_) CloseHandle(ev_);
    }
    bool ok() const { return h_ != INVALID_HANDLE_VALUE && ev_; }

    // Sends one VIA command and waits for its answer: the reply whose first `match` bytes
    // echo the request (VIA echoes the command; other traffic, such as usevia.app, is skipped).
    bool xfer(const uint8_t *req, size_t req_len, uint8_t *resp, size_t match) {
        for (int attempt = 0; attempt < 3; attempt++) {
            HidD_FlushQueue(h_);
            uint8_t out[kReport + 1] = {0};  // report ID 0, then the 32-byte report
            memcpy(out + 1, req, std::min(req_len, kReport));
            if (!io(true, out)) continue;
            const ULONGLONG deadline = GetTickCount64() + 1000;
            while (GetTickCount64() < deadline) {
                uint8_t in[kReport + 1];
                if (!io(false, in)) break;
                if (memcmp(in + 1, req, match) == 0) {
                    memcpy(resp, in + 1, kReport);
                    return true;
                }
            }
        }
        return false;
    }

private:
    bool io(bool write, uint8_t *buf) {
        OVERLAPPED ov = {};
        ov.hEvent = ev_;
        ResetEvent(ev_);
        DWORD n = 0;
        const BOOL done = write ? WriteFile(h_, buf, kReport + 1, &n, &ov) : ReadFile(h_, buf, kReport + 1, &n, &ov);
        if (!done && GetLastError() != ERROR_IO_PENDING) return false;
        if (WaitForSingleObject(ev_, 1000) != WAIT_OBJECT_0) {
            CancelIo(h_);
            GetOverlappedResult(h_, &ov, &n, TRUE);
            return false;
        }
        return GetOverlappedResult(h_, &ov, &n, FALSE) && n == kReport + 1;
    }

    HANDLE h_ = INVALID_HANDLE_VALUE;
    HANDLE ev_ = nullptr;
};

bool read_buffer(Hid &hid, uint8_t id, std::vector<uint8_t> &out) {
    for (size_t off = 0; off < out.size(); off += kChunk) {
        const uint8_t n = uint8_t(std::min(kChunk, out.size() - off));
        const uint8_t req[4] = {id, uint8_t(off >> 8), uint8_t(off), n};
        uint8_t resp[kReport];
        if (!hid.xfer(req, sizeof req, resp, 4)) return false;
        memcpy(out.data() + off, resp + 4, n);
    }
    return true;
}

bool write_buffer(Hid &hid, uint8_t id, const std::vector<uint8_t> &data) {
    for (size_t off = 0; off < data.size(); off += kChunk) {
        const uint8_t n = uint8_t(std::min(kChunk, data.size() - off));
        uint8_t req[kReport] = {id, uint8_t(off >> 8), uint8_t(off), n};
        memcpy(req + 4, data.data() + off, n);
        uint8_t resp[kReport];
        if (!hid.xfer(req, 4 + n, resp, 4)) return false;
    }
    return true;
}

bool dump(Hid &hid, via_snapshot &s) {
    uint8_t resp[kReport];
    const uint8_t ver[1] = {ID_GET_PROTOCOL_VERSION};
    if (!hid.xfer(ver, 1, resp, 1)) return false;
    const uint8_t layers[1] = {ID_KEYMAP_GET_LAYER_COUNT};
    if (!hid.xfer(layers, 1, resp, 1) || resp[1] == 0) return false;
    s.layers = resp[1];
    s.rows = kRows;
    s.cols = kCols;
    s.encoders = kEncoders;
    const uint8_t msize[1] = {ID_MACRO_GET_BUFFER_SIZE};
    if (!hid.xfer(msize, 1, resp, 1)) return false;
    s.macros.assign(size_t(resp[1]) << 8 | resp[2], 0);
    s.keymap.assign(size_t(s.layers) * kRows * kCols * 2, 0);
    s.encoder.assign(size_t(s.layers) * kEncoders * 4, 0);
    if (!read_buffer(hid, ID_KEYMAP_GET_BUFFER, s.keymap)) return false;
    size_t at = 0;
    for (uint8_t layer = 0; layer < s.layers; layer++) {
        for (uint8_t enc = 0; enc < kEncoders; enc++) {
            for (uint8_t cw = 0; cw < 2; cw++) {
                const uint8_t req[4] = {ID_KEYMAP_GET_ENCODER, layer, enc, cw};
                if (!hid.xfer(req, sizeof req, resp, 4)) return false;
                s.encoder[at++] = resp[4];
                s.encoder[at++] = resp[5];
            }
        }
    }
    return read_buffer(hid, ID_MACRO_GET_BUFFER, s.macros);
}

bool restore(Hid &hid, const via_snapshot &s) {
    if (!write_buffer(hid, ID_KEYMAP_SET_BUFFER, s.keymap)) return false;
    size_t at = 0;
    for (uint8_t layer = 0; layer < s.layers; layer++) {
        for (uint8_t enc = 0; enc < s.encoders; enc++) {
            for (uint8_t cw = 0; cw < 2; cw++, at += 2) {
                const uint8_t req[6] = {ID_KEYMAP_SET_ENCODER, layer, enc, cw, s.encoder[at], s.encoder[at + 1]};
                uint8_t resp[kReport];
                if (!hid.xfer(req, sizeof req, resp, 4)) return false;
            }
        }
    }
    return write_buffer(hid, ID_MACRO_SET_BUFFER, s.macros);
}

// ---- backup files ----------------------------------------------------------

void prepare_dir() {
    CreateDirectoryW(g_dir.substr(0, g_dir.rfind(L'\\')).c_str(), nullptr);
    CreateDirectoryW(g_dir.c_str(), nullptr);
    if (!g_locked) return;
    // SYSTEM and Administrators only, not inherited from ProgramData (where Users can read).
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorW(L"D:P(A;OICI;FA;;;SY)(A;OICI;FA;;;BA)", SDDL_REVISION_1,
                                                             &sd, nullptr)) {
        PACL dacl = nullptr;
        BOOL present = FALSE, defaulted = FALSE;
        GetSecurityDescriptorDacl(sd, &present, &dacl, &defaulted);
        // PROTECTED: drop what ProgramData would pass down; also applied to files already there.
        const DWORD err = SetNamedSecurityInfoW(const_cast<wchar_t *>(g_dir.c_str()), SE_FILE_OBJECT,
                                                DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                                nullptr, nullptr, dacl, nullptr);
        if (err != ERROR_SUCCESS) trace("via: couldn't lock %ls (%lu)", g_dir.c_str(), err);
        LocalFree(sd);
    }
}

std::vector<std::wstring> backup_names() {  // oldest first
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW fd;
    HANDLE f = FindFirstFileW((g_dir + L"\\via-*.bin").c_str(), &fd);
    if (f == INVALID_HANDLE_VALUE) return names;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) names.push_back(fd.cFileName);
    } while (FindNextFileW(f, &fd));
    FindClose(f);
    std::sort(names.begin(), names.end());
    return names;
}

bool load(const std::wstring &name, via_snapshot &s) {
    HANDLE f = CreateFileW((g_dir + L"\\" + name).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    std::vector<uint8_t> buf(256 * 1024);
    DWORD n = 0;
    const BOOL ok = ReadFile(f, buf.data(), DWORD(buf.size()), &n, nullptr);
    CloseHandle(f);
    return ok && via_parse(buf.data(), n, s);
}

// The newest backup that reads back, and its name.
bool latest(via_snapshot &s, std::wstring &name) {
    const auto names = backup_names();
    for (auto it = names.rbegin(); it != names.rend(); ++it) {
        if (load(*it, s)) {
            name = *it;
            return true;
        }
        trace("via: %ls unreadable, skipped", it->c_str());
    }
    return false;
}

bool save(const via_snapshot &s) {
    SYSTEMTIME t;
    GetLocalTime(&t);
    wchar_t name[64];
    swprintf(name, 64, L"via-%04u%02u%02u-%02u%02u%02u.bin", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
    const std::wstring path = g_dir + L"\\" + name, tmp = path + L".tmp";
    const std::vector<uint8_t> data = via_serialize(s);
    HANDLE f = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        trace("via: can't write a backup in %ls (%lu)", g_dir.c_str(), GetLastError());
        return false;
    }
    DWORD n = 0;
    const BOOL ok = WriteFile(f, data.data(), DWORD(data.size()), &n, nullptr) && n == data.size() && FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmp.c_str());
        trace("via: writing %ls failed", name);
        return false;
    }
    trace("via: saved %ls", name);
    auto names = backup_names();
    for (size_t i = 0; names.size() - i > kKeep; i++) DeleteFileW((g_dir + L"\\" + names[i]).c_str());
    return true;
}

// "via-20261207-093105.bin" -> "07/12/2026 09:31"
std::wstring when(const std::wstring &name) {
    if (name.size() < 19) return name;
    return name.substr(10, 2) + L"/" + name.substr(8, 2) + L"/" + name.substr(4, 4) + L" " + name.substr(13, 2) + L":" +
           name.substr(15, 2);
}

// ---- asking ----------------------------------------------------------------

enum class Answer { Yes, No, Failed };

// A Yes/No box on the console session's desktop, from the service or the standalone app.
// Blocks this thread (not the protocol's) until it's answered.
Answer ask(const std::wstring &backup) {
    const DWORD session = WTSGetActiveConsoleSessionId();
    if (session == 0xFFFFFFFF) return Answer::Failed;
    wchar_t title[] = L"Deskstrate: keyboard settings";
    const std::wstring text =
        L"Your keyboard's VIA settings look like they were reset: its macros are empty.\n\n"
        L"Restore the backup from " + when(backup) + L" (keymap, knob and macros)?\n\n"
        L"No keeps the keyboard as it is and backs that up instead.";
    DWORD resp = 0;
    if (!WTSSendMessageW(WTS_CURRENT_SERVER_HANDLE, session, title, DWORD(wcslen(title) * sizeof(wchar_t)),
                         const_cast<wchar_t *>(text.c_str()), DWORD(text.size() * sizeof(wchar_t)),
                         MB_YESNO | MB_ICONQUESTION | MB_SETFOREGROUND | MB_TOPMOST, 0, &resp, TRUE)) {
        trace("via: couldn't ask in session %lu (%lu)", session, GetLastError());
        return Answer::Failed;
    }
    return resp == IDYES ? Answer::Yes : resp == IDNO ? Answer::No : Answer::Failed;
}

// ---- the loop --------------------------------------------------------------

void log_diff(const char *what, const via_diff &d) {
    trace("via: %s: %zu keys, %zu knob slots differ, macros %s", what, d.keys, d.encoder_slots,
          d.macros ? "differ" : "same");
}

// One look at the keyboard. Returns how long until the next one.
DWORD check(const std::wstring &path) {
    via_snapshot now;
    {
        Hid hid(path);  // closed again before any question box, which can stay up for hours
        if (!hid.ok() || !dump(hid, now)) {
            trace("via: couldn't read the keyboard");
            return kRetryMs;
        }
    }
    via_snapshot last;
    std::wstring last_name;
    if (!latest(last, last_name)) {
        trace("via: first backup (%zu keys, %zu knob slots, %zu-byte macro buffer)", now.keys(), now.encoder_slots(),
              now.macros.size());
        return save(now) ? kPeriodMs : kRetryMs;
    }
    if (now == last) return kPeriodMs;
    const via_diff d = via_compare(now, last);
    if (!via_looks_wiped(now, last)) {
        log_diff("changed since the last backup", d);
        return save(now) ? kPeriodMs : kRetryMs;
    }

    log_diff("macros empty, looks reset", d);
    if (!now.same_shape(last)) {
        trace("via: the backup doesn't fit this keyboard (other layer count or macro size); not offering it");
        return save(now) ? kPeriodMs : kRetryMs;
    }
    switch (ask(last_name)) {
        case Answer::No:
            trace("via: declined; keeping the keyboard as it is");
            return save(now) ? kPeriodMs : kRetryMs;
        case Answer::Failed:
            return kRetryMs;
        case Answer::Yes:
            break;
    }
    // The keyboard may have moved away (KVM) while the box was up: open it again.
    const std::wstring again = find_keyboard();
    Hid hid2(again);
    via_snapshot back;
    if (again.empty() || !hid2.ok() || !restore(hid2, last) || !dump(hid2, back)) {
        trace("via: restoring %ls failed; will offer it again", last_name.c_str());
        return kRetryMs;
    }
    if (back != last) {
        log_diff("restored but reads back different", via_compare(back, last));
        return kRetryMs;
    }
    trace("via: restored %ls, read back identical", last_name.c_str());
    return kPeriodMs;
}

DWORD WINAPI run(LPVOID) {
    prepare_dir();
    bool present = false;
    ULONGLONG due = 0;
    do {
        const std::wstring path = find_keyboard();
        const ULONGLONG now = GetTickCount64();
        if (path.empty()) {
            if (present) trace("via: keyboard gone");
            present = false;
            continue;
        }
        if (!present) {
            trace("via: keyboard here");
            present = true;
            due = now + kSettleMs;
        }
        if (now >= due) due = GetTickCount64() + check(path);
    } while (WaitForSingleObject(g_stop, kPollMs) == WAIT_TIMEOUT);
    return 0;
}

}  // namespace

void start(const std::wstring &dir, bool locked) {
    if (g_thread || dir.empty()) return;
    g_dir = dir;
    g_locked = locked;
    g_stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_thread = CreateThread(nullptr, 0, run, nullptr, 0, nullptr);
    trace("via: keyboard backups in %ls", g_dir.c_str());
}

void stop() {
    if (!g_thread) return;
    SetEvent(g_stop);
    // A question box can hold the thread; don't hold up shutdown for it.
    WaitForSingleObject(g_thread, 3000);
    CloseHandle(g_thread);
    g_thread = nullptr;
}

}  // namespace via
