# keisho-bench: the core and the software renderer timed with no window, GUI
# or audio device. Built only with SM2_CORE_ONLY.

enable_language(ASM)

add_executable(keisho-bench
    keisho_bench.cpp
    games_xml.S
)
set_source_files_properties(games_xml.S PROPERTIES
    COMPILE_DEFINITIONS "KEISHO_GAMES_XML=\"${CMAKE_SOURCE_DIR}/data/games.xml\""
    OBJECT_DEPENDS "${CMAKE_SOURCE_DIR}/data/games.xml"
)
if(DEFINED KEISHO_BENCH_HOST)
    target_compile_definitions(keisho-bench PRIVATE KEISHO_BENCH_HOST="${KEISHO_BENCH_HOST}")
endif()
target_link_libraries(keisho-bench PRIVATE sm2_machines sm2_warnings)
if(PS5)
    set_target_properties(keisho-bench PROPERTIES OUTPUT_NAME keisho-bench.elf)
endif()
