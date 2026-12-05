# naomi-touch — высокочастотный сенсорный конвейер (SCHED_FIFO evdev, фильтрация ладони,
# VSync-ресемплинг, LSQ2 трекер скорости, инерция SplineOverScroller, конечный автомат
# системных жестов и двухрежимный маршрутизатор Wayland-клиентов).
add_library(naomi-touch STATIC
    touch_types.h
    evdev_touch_reader.h evdev_touch_reader.cpp
    palm_rejector.h palm_rejector.cpp
    velocity_tracker.h velocity_tracker.cpp
    touch_resampler.h touch_resampler.cpp
    spline_scroller.h spline_scroller.cpp
    gesture_recognizer.h gesture_recognizer.cpp
    client_touch_router.h client_touch_router.cpp
    touch_pipeline.h touch_pipeline.cpp
)
set_target_properties(naomi-touch PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(naomi-touch PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(naomi-touch PUBLIC
    Qt6::Core
    Qt6::Gui
    Qt6::GuiPrivate
    Qt6::Quick
    Qt6::WaylandCompositor
    Qt6::WaylandCompositorPrivate
)
