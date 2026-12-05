# naomi-display-rx — приёмник второго монитора Windows (PopkaLink / PopkaDisplay-Win):
# аппаратное декодирование HEVC/H.264 через GStreamer + zero-copy RHI NV12 плоскости,
# отдельный курсорный слой со сглаживанием, USB TCP (adb) + Wi-Fi UDP/NACK + X25519/AES-256-GCM,
# звук 48 кГц через PulseAudio и прямой каст видео (MovieOpen).
pkg_check_modules(GST REQUIRED IMPORTED_TARGET gstreamer-1.0)
pkg_check_modules(OPENSSL REQUIRED IMPORTED_TARGET libcrypto)

add_library(naomi-display-rx STATIC
    popkalink_proto.h
    popkalink_crypto.cpp popkalink_crypto.h
    display_decoder.cpp display_decoder.h
    cursor_overlay.cpp cursor_overlay.h
    audio_player.cpp audio_player.h
    display_rx_service.cpp display_rx_service.h)

target_include_directories(naomi-display-rx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(naomi-display-rx PUBLIC
    Qt6::Core Qt6::Gui Qt6::GuiPrivate Qt6::Quick Qt6::QuickPrivate Qt6::Network
    PkgConfig::GST PkgConfig::OPENSSL -l:libpulse-simple.so.0)
