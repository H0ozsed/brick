# Tests of the application.
#
# The scripting tests start Python but no window, so they run anywhere,
# including CI machines without a display or a GPU.

add_executable(${APP_NAME}_scripting_test
    ScriptingTest.cpp
)

target_link_libraries(${APP_NAME}_scripting_test PRIVATE
    ${APP_NAME}_scripting
)

# The application's real script: catches a syntax error or a hook that no
# longer matches the bindings.
add_test(NAME scripting.app_script
    COMMAND ${APP_NAME}_scripting_test ${CMAKE_SOURCE_DIR}/scripts app
)

# Fixture scripts for the behaviour of the host bindings.
add_test(NAME scripting.bindings
    COMMAND ${APP_NAME}_scripting_test
        ${CMAKE_CURRENT_SOURCE_DIR}/scripts fixture
)

# The tour of the mais runtime (platforms/desktop/ScriptingTour.cpp with
# scripts/features.py): one check per feature, without a window. It runs the
# application itself, from its runtime directory, where the scripts are
# copied.
# Brick Chantier: the example models are written as text lines by
# scripts/bim.py, then read and written back by the C++ model.
add_executable(${APP_NAME}_bim_test
    BimTest.cpp
)

target_link_libraries(${APP_NAME}_bim_test PRIVATE
    ${APP_NAME}_bim
)

find_package(Python3 COMPONENTS Interpreter REQUIRED)

add_test(NAME bim.models
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/bim.py check
        ${CMAKE_SOURCE_DIR}/web/examples/bim/maison.bim.json
        ${CMAKE_SOURCE_DIR}/web/examples/bim/immeuble.bim.json
        ${CMAKE_SOURCE_DIR}/web/examples/bim/hangar.bim.json
)

add_test(NAME bim.lines
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/scripts/bim.py lines
        ${CMAKE_SOURCE_DIR}/web/examples/bim/maison.bim.json
        ${CMAKE_SOURCE_DIR}/web/examples/bim/immeuble.bim.json
        ${CMAKE_SOURCE_DIR}/web/examples/bim/hangar.bim.json
        ${CMAKE_CURRENT_BINARY_DIR}/bim-lines
)
set_tests_properties(bim.lines PROPERTIES FIXTURES_SETUP bim_lines)

add_test(NAME bim.geometry
    COMMAND ${APP_NAME}_bim_test ${CMAKE_CURRENT_BINARY_DIR}/bim-lines
)
set_tests_properties(bim.geometry PROPERTIES FIXTURES_REQUIRED bim_lines)

add_test(NAME scripting.tour
    COMMAND ${APP_NAME} --scripting-tour
    WORKING_DIRECTORY $<TARGET_FILE_DIR:${APP_NAME}>
)
set_tests_properties(scripting.tour PROPERTIES
    PASS_REGULAR_EXPRESSION "all checks passed"
    TIMEOUT 120
)

# Opens the window, draws 120 frames and exits. Off by default because it
# needs a display and a Vulkan driver: -DAPP_ENABLE_GPU_TESTS=ON.
if(APP_ENABLE_GPU_TESTS)
    add_test(NAME app.smoke
        COMMAND ${APP_NAME}
        WORKING_DIRECTORY $<TARGET_FILE_DIR:${APP_NAME}>
    )
    set_tests_properties(app.smoke PROPERTIES
        ENVIRONMENT "GETTING_STARTED_MAX_FRAMES=120"
        PASS_REGULAR_EXPRESSION "app.py: stopped after 120 frames"
        TIMEOUT 120
    )
endif()
