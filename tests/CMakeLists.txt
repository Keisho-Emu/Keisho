add_executable(input_hotplug_test input_hotplug_test.cpp)
target_link_libraries(input_hotplug_test PRIVATE sm2_osd)
add_test(NAME input_hotplug COMMAND input_hotplug_test)
target_compile_definitions(input_hotplug_test PRIVATE SM2_GAMES_XML="${CMAKE_SOURCE_DIR}/data/games.xml")
