# Fetch Catch2
include(FetchContent)
FetchContent_Declare(
    Catch2
    GIT_REPOSITORY https://github.com/catchorg/Catch2.git
    GIT_TAG v3.4.0
)
FetchContent_MakeAvailable(Catch2)

# Test executable
add_executable(safeapi_tests
    test_main.cpp
    test_source_file.cpp
    test_lexer.cpp
    test_parser.cpp
    test_parser_recovery.cpp
    test_visitor.cpp
    test_semantic.cpp
    test_ir.cpp
    test_graph.cpp
    test_security.cpp
    test_milestone6.cpp
)

target_include_directories(safeapi_tests PRIVATE
    ${CMAKE_SOURCE_DIR}/compiler/include
)

target_link_libraries(safeapi_tests PRIVATE
    safeapi_lib
    Catch2::Catch2WithMain
)

# Tests must not depend on the working directory ctest happens to launch from.
target_compile_definitions(safeapi_tests PRIVATE
    SAFEAPI_PROJECT_ROOT="${CMAKE_SOURCE_DIR}"
)

# Register tests
list(APPEND CMAKE_MODULE_PATH ${catch2_SOURCE_DIR}/extras)
include(CTest)
include(Catch)
catch_discover_tests(safeapi_tests)
