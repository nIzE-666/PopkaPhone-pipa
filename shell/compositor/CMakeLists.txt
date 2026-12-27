# naomi-compositor — физический движок прерываемых пружин, плавный автоповорот,
# планшетный менеджер окон (Fullscreen / Split-Screen / Floating PiP / per-app cgroup.freeze / IME insets)
# и системный мост планшета (MPRIS, pipa-mode, pipa-tg-proxy, org.freedesktop.Notifications).
add_library(naomi-compositor STATIC
    g2_squircle.h
    monolith_surface.h monolith_surface.cpp
    spring_engine.h spring_engine.cpp
    rotation_animator.h rotation_animator.cpp
    app_scene_profile.h app_scene_profile.cpp
    drop_shelf_model.h drop_shelf_model.cpp
    omni_search_model.h omni_search_model.cpp
    tablet_window_manager.h tablet_window_manager.cpp
    tablet_status_bridge.h tablet_status_bridge.cpp
    widget_layout_controller.h widget_layout_controller.cpp
    app_catalog_controller.h app_catalog_controller.cpp
    solaris_settings.h solaris_settings.cpp
)
set_target_properties(naomi-compositor PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(naomi-compositor PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(naomi-compositor PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::DBus
)
