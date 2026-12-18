idf_component_register(
    SRCS "main.cpp" "usb.cpp" "usb_desc.c" "audio.cpp" "udp.cpp" "update.cpp" "identity.cpp" "kvm_link.cpp" "backplane.cpp"
    INCLUDE_DIRS "."
    REQUIRES app_update backplane esp_driver_uart nvs_flash esp_app_format esp_driver_gpio esp_driver_i2s esp_netif esp_timer esp_wifi
             kvm_proto ds_hid usb_ids lwip ota_pull status_led wifi_sta
)

# TinyUSB's USB audio class, which esp_tinyusb's Kconfig doesn't cover: a UAC1 speaker,
# 48 kHz 16-bit stereo, with a feedback endpoint (usb_desc.c). PUBLIC so this component's
# sources see the same configuration.
# (From the registry it is espressif__esp_tinyusb; from a local override_path, esp_tinyusb.)
idf_build_get_property(build_components BUILD_COMPONENTS)
if("espressif__esp_tinyusb" IN_LIST build_components)
    idf_component_get_property(tusb_lib espressif__esp_tinyusb COMPONENT_LIB)
else()
    idf_component_get_property(tusb_lib esp_tinyusb COMPONENT_LIB)
endif()
target_compile_definitions(${tusb_lib} PUBLIC
    CFG_TUD_AUDIO=1
    CFG_TUD_AUDIO_ENABLE_EP_OUT=1
    CFG_TUD_AUDIO_ENABLE_FEEDBACK_EP=1
    # (48 + 1) frames x 3 bytes x 2 channels: TUD_AUDIO_EP_SIZE(false, 48000, 3, 2)
    CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX=294
    # 8 x the endpoint (~8 ms; the feedback holds it half full, ~4 ms of latency). With a
    # 10 ms FreeRTOS tick a 4 ms FIFO overflowed between the audio task's wakes and lost
    # ~60% of the stream; the bridge now runs a 1 ms tick (sdkconfig.defaults).
    CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ=2352
    # HID control buffer: room for a 1031-byte UPDATE report plus its ID (ds_hid.h).
    CFG_TUD_HID_EP_BUFSIZE=1040
)
