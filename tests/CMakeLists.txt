file(GLOB_RECURSE TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
list(APPEND TEST_SOURCES ${SOURCES})
list(REMOVE_ITEM TEST_SOURCES "${PROJECT_SOURCE_DIR}/src/main.cpp")

add_executable(tests ${TEST_SOURCES})

target_link_libraries(tests PRIVATE
    nlohmann_json
    Catch2::Catch2WithMain
    cpr
    Boost::hash2
    Boost::process
    mpv::mpv
    miniz
    arbor::sdl
    plutovg::plutovg
    OpenGL::GL
    webview::core
    sqlite_orm::sqlite_orm
)

if(NOT WIN32)
    target_link_libraries(tests PRIVATE SDBusCpp::sdbus-c++)
endif()

target_compile_definitions(tests PRIVATE
    MUSIQ_INSTALLED_RESOURCE_ROOT="${MUSIQ_INSTALLED_RESOURCE_ROOT}"
)

if(MSVC)
    target_compile_options(tests PRIVATE /utf-8 $<$<CXX_COMPILER_ID:MSVC>:/Zc:preprocessor>)
    target_compile_definitions(tests PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
endif()

if(WIN32)
    add_custom_command(TARGET tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            $<TARGET_RUNTIME_DLLS:tests> $<TARGET_FILE_DIR:tests>
        COMMAND_EXPAND_LISTS VERBATIM)
endif()

catch_discover_tests(tests
    WORKING_DIRECTORY "$<TARGET_FILE_DIR:tests>"
    DISCOVERY_MODE PRE_TEST
)

add_test(
    NAME youtube_endpoint_tests
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/python/server.py" "$<TARGET_FILE:tests>"
)

add_test(
    NAME playlist_recommendations_endpoint_tests
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/python/playlist-recommendations.py" "$<TARGET_FILE:tests>"
)
