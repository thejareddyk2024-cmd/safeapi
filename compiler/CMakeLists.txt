cmake_minimum_required(VERSION 3.20)

# Library of all compiler source files so tests can link against it
add_library(safeapi_lib STATIC
    src/source_file.cpp
    src/token.cpp
    src/diagnostic.cpp
    src/lexer.cpp
    src/ast.cpp
    src/parser.cpp
    src/semantic.cpp
    src/ir.cpp
    src/codegen.cpp
    src/typed_ir.cpp
    src/pass_manager.cpp
    src/policy_graph.cpp
    src/security_analyzer.cpp
    src/interpreter.cpp
    src/optimizer.cpp
    src/js_codegen.cpp
)

target_include_directories(safeapi_lib PUBLIC include)
target_compile_features(safeapi_lib PUBLIC cxx_std_20)

if(MSVC)
    target_compile_options(safeapi_lib PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(safeapi_lib PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Compiler executable
add_executable(safeapi src/main.cpp)
target_link_libraries(safeapi PRIVATE safeapi_lib)
target_compile_features(safeapi PRIVATE cxx_std_20)

if(MSVC)
    target_compile_options(safeapi PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(safeapi PRIVATE -Wall -Wextra -Wpedantic)
endif()

install(TARGETS safeapi DESTINATION bin)

# Measurement/QA drivers reuse the real compiler library; no simulated timings.
add_executable(safeapi_measure tools/measure.cpp)
target_link_libraries(safeapi_measure PRIVATE safeapi_lib)
add_executable(safeapi_equivalence tools/equivalence.cpp)
target_link_libraries(safeapi_equivalence PRIVATE safeapi_lib)
