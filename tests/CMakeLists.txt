find_program(DBUS_RUN_SESSION dbus-run-session REQUIRED)

add_executable(capture-test capture_test.cpp)
target_link_libraries(capture-test PRIVATE HolonightScreenshot::Capture Qt6::Test)
add_test(NAME capture COMMAND capture-test)
add_test(NAME cli COMMAND ${CMAKE_COMMAND} -DAPP=$<TARGET_FILE:holonight-screenshot>
  -P "${CMAKE_CURRENT_SOURCE_DIR}/cli.cmake")
set_tests_properties(capture cli PROPERTIES TIMEOUT 10)

add_executable(grim-test grim_test.cpp)
target_link_libraries(grim-test PRIVATE HolonightScreenshot::Capture Qt6::Test)
add_test(NAME grim COMMAND grim-test)
set_tests_properties(grim PROPERTIES TIMEOUT 30)

add_executable(region-test region_test.cpp)
target_link_libraries(region-test PRIVATE HolonightScreenshot::Capture Qt6::Test)
add_test(NAME region COMMAND region-test)
set_tests_properties(region PROPERTIES TIMEOUT 10 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(png-output-test png_output_test.cpp)
add_executable(png-benchmark EXCLUDE_FROM_ALL png_benchmark.cpp)
target_include_directories(png-benchmark PRIVATE ../src/capture)
target_link_libraries(png-benchmark PRIVATE screenshot-output)
target_link_libraries(png-output-test PRIVATE screenshot-output Qt6::Test)
add_test(NAME png-output COMMAND png-output-test)
set_tests_properties(png-output PROPERTIES TIMEOUT 15 ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=")

if(NOT SCREENSHOT_USE_INSTALLED_CAPTURE)
  find_package(Wayland REQUIRED COMPONENTS Server)
  set(layer_xml "${CMAKE_CURRENT_SOURCE_DIR}/../apps/screenshot/wlr-layer-shell-unstable-v1.xml")
  set(layer_header "${CMAKE_CURRENT_BINARY_DIR}/layer-shell-server.h")
  add_custom_command(OUTPUT "${layer_header}"
    COMMAND Wayland::Scanner server-header "${layer_xml}" "${layer_header}"
    DEPENDS "${layer_xml}" VERBATIM)
  add_executable(countdown-test countdown_test.cpp "${layer_header}")
  target_include_directories(countdown-test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}" ../apps/screenshot)
  target_link_libraries(countdown-test PRIVATE screenshot-countdown HolonightScreenshot::Capture Qt6::Test Wayland::Server)
  add_test(NAME countdown COMMAND countdown-test)
  set_tests_properties(countdown PROPERTIES TIMEOUT 20)

  foreach(protocol ext-foreign-toplevel-list ext-image-capture-source ext-image-copy-capture
    holonight-window-capture holonight-workspace-membership wlr-foreign-toplevel-management-unstable)
    if(protocol MATCHES "^ext-")
      set(xml "${wayland_protocols_dir}/staging/${protocol}/${protocol}-v1.xml")
    else()
      set(xml "${PROJECT_SOURCE_DIR}/protocols/${protocol}-v1.xml")
    endif()
    set(header "${CMAKE_CURRENT_BINARY_DIR}/${protocol}-server.h")
    add_custom_command(OUTPUT "${header}"
      COMMAND Wayland::Scanner server-header "${xml}" "${header}"
      DEPENDS "${xml}" VERBATIM)
    list(APPEND session_protocol_headers "${header}")
  endforeach()
  add_executable(session-test session_test.cpp ${session_protocol_headers}
    ../apps/screenshot/workflow.cpp ../apps/screenshot/launcher.qrc)
  set_target_properties(session-test PROPERTIES AUTORCC ON)
  target_include_directories(session-test PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
  target_link_libraries(session-test PRIVATE HolonightScreenshot::Capture screenshot-output screenshot-editor screenshot-config
    Qt6::DBus Qt6::Quick Qt6::Test Wayland::Server screenshot-countdown)
  target_compile_definitions(session-test PRIVATE SCREENSHOT_APP="$<TARGET_FILE:holonight-screenshot>")
  add_dependencies(session-test holonight-screenshot)
  add_test(NAME session COMMAND "${DBUS_RUN_SESSION}"
    "--config-file=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/dbus-session.conf" -- $<TARGET_FILE:session-test>)
  set_tests_properties(session PROPERTIES TIMEOUT 90
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_QUICK_CONTROLS_HOVER_ENABLED=1")
endif()

add_executable(launcher-test launcher_test.cpp ../apps/screenshot/launcher.qrc)
set_target_properties(launcher-test PROPERTIES AUTORCC ON)
target_link_libraries(launcher-test PRIVATE Qt6::QuickControls2 Qt6::Test)
add_test(NAME launcher COMMAND launcher-test)
set_tests_properties(launcher PROPERTIES TIMEOUT 15
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_QUICK_CONTROLS_STYLE=Basic")

add_executable(editor-test editor_test.cpp)
target_link_libraries(editor-test PRIVATE screenshot-editor Qt6::Test)
add_test(NAME editor COMMAND editor-test)
set_tests_properties(editor PROPERTIES TIMEOUT 10 ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(region-preview-test region_preview_test.cpp ../src/capture/region-preview.qrc)
set_target_properties(region-preview-test PROPERTIES AUTORCC ON)
target_link_libraries(region-preview-test PRIVATE Qt6::QuickControls2 Qt6::Test)
add_test(NAME region-preview COMMAND region-preview-test)
set_tests_properties(region-preview PROPERTIES TIMEOUT 10
  ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_QUICK_CONTROLS_STYLE=Basic")

if(NOT SCREENSHOT_USE_INSTALLED_CAPTURE)
  add_executable(region-overlay-test region_overlay_test.cpp)
  target_link_libraries(region-overlay-test PRIVATE HolonightScreenshot::Capture Qt6::Quick Qt6::Test)
  add_test(NAME region-overlay COMMAND region-overlay-test)
  set_tests_properties(region-overlay PROPERTIES TIMEOUT 15 ENVIRONMENT
    "QT_QPA_PLATFORM=offscreen;QT_QPA_PLATFORMTHEME=;QT_QUICK_CONTROLS_STYLE=Basic;QT_QUICK_BACKEND=software")
endif()

add_executable(color-picker-test color_picker_test.cpp)
target_link_libraries(color-picker-test PRIVATE Qt6::DBus Qt6::Test)
target_compile_definitions(color-picker-test PRIVATE COLOR_PICKER_APP="$<TARGET_FILE:holonight-color-picker>")
add_dependencies(color-picker-test holonight-color-picker)
add_test(NAME color-picker COMMAND "${DBUS_RUN_SESSION}"
  "--config-file=${CMAKE_CURRENT_SOURCE_DIR}/fixtures/dbus-session.conf" -- $<TARGET_FILE:color-picker-test>)
set_tests_properties(color-picker PROPERTIES TIMEOUT 45)
