# Included by engine/CMakeLists.txt when PS2_GAME_LIBRARY is on: ps2run becomes WildArms3Recomp, the program that is shipped, with
# builder/ beside it, which holds what the game is built with on the player's PC.
set(WA3_ROOT "${CMAKE_SOURCE_DIR}/..")
file(STRINGS "${WA3_ROOT}/VERSION" WA3_VERSION LIMIT_COUNT 1)
set(WA3_VERSION_SUFFIX "" CACHE STRING "added to the version, for example -dev.1a2b3c4")
enable_language(C)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
add_subdirectory("${WA3_ROOT}/lib/recomp_achievements" recomp_achievements)
target_sources(ps2run PRIVATE host/game_library.cpp ../launcher/launcher.cpp ../launcher/builder.cpp ../launcher/game_disc.cpp ../launcher/setup_window.cpp
    ../launcher/file_dialog.cpp ../launcher/achievements.cpp)
target_include_directories(ps2run PRIVATE host runtime/src ../launcher)
target_compile_definitions(ps2run PRIVATE PS2_GAME_LIBRARY SDL_MAIN_HANDLED "WA3_VERSION=\"${WA3_VERSION}${WA3_VERSION_SUFFIX}\"")
target_link_libraries(ps2run PRIVATE rl_achievements)
if(WIN32)
    target_link_libraries(ps2run PRIVATE ole32 uuid shell32)
endif()
set_target_properties(ps2run PROPERTIES OUTPUT_NAME WildArms3Recomp RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/app")

set(WA3_ZIG "" CACHE PATH "Folder of the zig that is shipped (tools/fetch_zig.sh)")
add_custom_target(wa3_builder ALL
    COMMAND ${CMAKE_COMMAND} -E rm -rf "${CMAKE_BINARY_DIR}/app/builder"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/app/builder/include/ps2" "${CMAKE_BINARY_DIR}/app/builder/gamelib"
    COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:eerecomp> $<TARGET_FILE:vurecomp> "${WA3_ROOT}/config/entries.txt" "${WA3_ROOT}/config/probes.txt" "${CMAKE_BINARY_DIR}/app/builder"
    COMMAND ${CMAKE_COMMAND} -E copy "${WA3_ROOT}/launcher/gamelib/gamelib.cpp" "${CMAKE_BINARY_DIR}/app/builder/gamelib"
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/runtime/include/ps2" "${CMAKE_BINARY_DIR}/app/builder/include/ps2"
    VERBATIM)
add_dependencies(wa3_builder eerecomp vurecomp)
if(WA3_ZIG)
    add_custom_command(TARGET wa3_builder POST_BUILD COMMAND ${CMAKE_COMMAND} -E create_symlink "${WA3_ZIG}" "${CMAKE_BINARY_DIR}/app/builder/zig" VERBATIM)
endif()

# Part of the stamp on a player's built game (builder.cpp): when the code that reads the disc changes, the game is built again.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${WA3_ROOT}/launcher/game_disc.cpp")
file(SHA256 "${WA3_ROOT}/launcher/game_disc.cpp" WA3_DISC_READER)
set_source_files_properties("${WA3_ROOT}/launcher/builder.cpp" PROPERTIES COMPILE_DEFINITIONS "WA3_DISC_READER=\"${WA3_DISC_READER}\"")
