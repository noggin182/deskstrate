// Which host this host link serves, and which board it runs on. Both are kept in NVS, so
// one release image serves every host link: a bench build with them set in menuconfig
// (Deskstrate host link) stores them once, and later builds with them blank, like the
// releases, keep the stored ones. Same idea as the Wi-Fi credentials (wifi_sta.h).
#pragma once

#include <cstdint>

namespace identity {

// Call first thing in app_main.
void load();

// kvm_proto's host letter: KVM_HOST_MAC ('M') or KVM_HOST_PC ('P'). Mac until set.
uint8_t host();

// The host's volume field in STATE / REQUEST (KVM_LEVEL_MAC or KVM_LEVEL_PC).
int level_index();

// "Mac" or "PC", for logs.
const char *name();

// The onboard WS2812's GPIO (48 on a Super Mini, 21 on an S3-Zero), -1 for none.
int led_gpio();

}  // namespace identity
