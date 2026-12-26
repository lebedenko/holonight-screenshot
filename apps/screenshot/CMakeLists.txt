find_package(tomlplusplus CONFIG REQUIRED)

add_library(screenshot-config STATIC config.cpp)
target_link_libraries(screenshot-config PUBLIC Qt6::Core PRIVATE tomlplusplus::tomlplusplus)
target_include_directories(screenshot-config PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(screenshot-output STATIC png_output.cpp)
target_link_libraries(screenshot-output PUBLIC Qt6::Widgets PRIVATE HolonightScreenshot::Capture)
target_include_directories(screenshot-output PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(screenshot-editor STATIC editor_document.cpp)
target_link_libraries(screenshot-editor PUBLIC Qt6::Gui)
target_include_directories(screenshot-editor PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

add_executable(holonight-screenshot main.cpp workflow.cpp launcher.qrc)
set_target_properties(holonight-screenshot PROPERTIES AUTORCC ON)
target_compile_definitions(holonight-screenshot PRIVATE SCREENSHOT_VERSION="${PROJECT_VERSION}")
target_link_libraries(holonight-screenshot PRIVATE
  HolonightScreenshot::Capture screenshot-output screenshot-editor screenshot-config Qt6::DBus Qt6::Quick Wayland::Client)
install(TARGETS holonight-screenshot RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES org.holonight.Screenshot.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
install(FILES holonight-screenshot.svg DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps")

add_library(screenshot-countdown STATIC countdown_surface.cpp countdown.cpp)
target_link_libraries(screenshot-countdown PRIVATE HolonightScreenshot::Capture Qt6::Gui Wayland::Client)
target_include_directories(screenshot-countdown PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
function(countdown_protocol name xml)
  set(header "${CMAKE_CURRENT_BINARY_DIR}/${name}-client.h")
  set(code "${CMAKE_CURRENT_BINARY_DIR}/${name}-protocol.c")
  add_custom_command(OUTPUT "${header}" "${code}"
    COMMAND Wayland::Scanner client-header "${xml}" "${header}"
    COMMAND Wayland::Scanner private-code "${xml}" "${code}"
    DEPENDS "${xml}" VERBATIM)
  target_sources(screenshot-countdown PRIVATE "${header}" "${code}")
endfunction()
countdown_protocol(layer-shell "${CMAKE_CURRENT_SOURCE_DIR}/wlr-layer-shell-unstable-v1.xml")
# Layer shell references xdg_popup in its get_popup request.
countdown_protocol(xdg-shell "${wayland_protocols_dir}/stable/xdg-shell/xdg-shell.xml")
countdown_protocol(viewporter "${wayland_protocols_dir}/stable/viewporter/viewporter.xml")
countdown_protocol(fractional-scale "${wayland_protocols_dir}/staging/fractional-scale/fractional-scale-v1.xml")
target_link_libraries(holonight-screenshot PRIVATE screenshot-countdown)
