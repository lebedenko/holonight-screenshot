add_executable(holonight-color-picker main.cpp)
target_link_libraries(holonight-color-picker PRIVATE Qt6::DBus Qt6::Widgets)
install(TARGETS holonight-color-picker RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES org.holonight.ColorPicker.desktop DESTINATION "${CMAKE_INSTALL_DATADIR}/applications")
