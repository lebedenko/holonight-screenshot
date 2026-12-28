add_library(screenshot-capture STATIC
  annotations.cpp capture_session.cpp capture_frame.cpp desktop_acquisition.h capture_controller.cpp grim_acquisition.cpp region_selection.cpp region_overlay.cpp png_encoder.cpp)
add_library(HolonightScreenshot::Capture ALIAS screenshot-capture)
set_target_properties(screenshot-capture PROPERTIES EXPORT_NAME Capture POSITION_INDEPENDENT_CODE ON)
target_compile_features(screenshot-capture PUBLIC cxx_std_23)
target_include_directories(screenshot-capture PUBLIC
  "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
  "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}/holonight/screenshot>")
target_link_libraries(screenshot-capture PUBLIC Qt6::Core Qt6::Gui
  PRIVATE Qt6::Quick Qt6::QuickControls2 Wayland::Client LayerShellQt::Interface)
set_target_properties(screenshot-capture PROPERTIES AUTORCC ON)
target_sources(screenshot-capture PRIVATE region-preview.qrc)

install(TARGETS screenshot-capture EXPORT HolonightScreenshotTargets ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
install(FILES capture_session.h capture_frame.h capture_controller.h desktop_acquisition.h grim_acquisition.h
  annotations.h region_selection.h region_overlay.h png_encoder.h DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/holonight/screenshot)

foreach(protocol ext-foreign-toplevel-list ext-image-capture-source ext-image-copy-capture
    holonight-window-capture holonight-workspace-membership wlr-foreign-toplevel-management-unstable)
  if(protocol MATCHES "^ext-")
    set(xml "${wayland_protocols_dir}/staging/${protocol}/${protocol}-v1.xml")
  else()
    set(xml "${PROJECT_SOURCE_DIR}/protocols/${protocol}-v1.xml")
  endif()
  if(NOT EXISTS "${xml}")
    message(FATAL_ERROR "Wayland protocol XML not found: ${xml}")
  endif()
  set(header "${CMAKE_CURRENT_BINARY_DIR}/wayland-${protocol}-v1-client-protocol.h")
  set(code "${CMAKE_CURRENT_BINARY_DIR}/wayland-${protocol}-v1-protocol.c")
  add_custom_command(OUTPUT "${header}" "${code}"
    COMMAND Wayland::Scanner client-header "${xml}" "${header}"
    COMMAND Wayland::Scanner private-code "${xml}" "${code}"
    DEPENDS "${xml}" VERBATIM)
  target_sources(screenshot-capture PRIVATE "${header}" "${code}")
endforeach()
target_include_directories(screenshot-capture PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
