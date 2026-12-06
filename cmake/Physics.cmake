# Jolt Physics, the rigid body engine behind brick::Physics.
#
# Fetched at a pinned release and built as a small static library: no
# samples, tests, viewer, debug renderer or profiler. RTTI and exceptions
# stay on so it links into the application as is. Jolt puts every
# definition its headers need (JPH_*) on the Jolt target as PUBLIC, so
# linking Jolt is enough for the consumer.
#
# The options are set inside a block() so they do not leak into the rest of
# the build (BUILD_SHARED_LIBS in particular).

include(FetchContent)

set(APP_JOLT_REVISION v5.3.0 CACHE STRING "Jolt Physics git tag")

FetchContent_Declare(JoltPhysics
    GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
    GIT_TAG ${APP_JOLT_REVISION}
    GIT_SHALLOW TRUE
    SOURCE_SUBDIR Build
)

block(SCOPE_FOR VARIABLES)
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)

    # Lean build: only the library.
    set(TARGET_UNIT_TESTS OFF)
    set(TARGET_HELLO_WORLD OFF)
    set(TARGET_PERFORMANCE_TEST OFF)
    set(TARGET_SAMPLES OFF)
    set(TARGET_VIEWER OFF)
    set(ENABLE_INSTALL OFF)
    set(BUILD_SHARED_LIBS OFF)
    set(JPH_ENABLE_VULKAN OFF)
    set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF)
    set(PROFILER_IN_DEBUG_AND_RELEASE OFF)
    set(ENABLE_OBJECT_STREAM OFF)

    # Compile like the application.
    set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF)
    set(ENABLE_ALL_WARNINGS OFF)
    set(INTERPROCEDURAL_OPTIMIZATION OFF)
    set(CPP_RTTI_ENABLED ON)
    set(CPP_EXCEPTIONS_ENABLED ON)
    set(OVERRIDE_CXX_FLAGS OFF)
    set(FLOATING_POINT_EXCEPTIONS_ENABLED OFF)
    set(USE_ASSERTS OFF)
    set(DOUBLE_PRECISION OFF)
    set(GENERATE_DEBUG_SYMBOLS OFF)

    # Portable x86-64: SSE4.2 only, so the demo runs on any machine.
    set(USE_AVX OFF)
    set(USE_AVX2 OFF)
    set(USE_AVX512 OFF)
    set(USE_LZCNT OFF)
    set(USE_TZCNT OFF)
    set(USE_F16C OFF)
    set(USE_FMADD OFF)

    FetchContent_MakeAvailable(JoltPhysics)
endblock()

# The simulation is far too slow at -O0: optimise Jolt even in Debug.
if(NOT MSVC)
    target_compile_options(Jolt PRIVATE $<$<CONFIG:Debug>:-O2>)
endif()
