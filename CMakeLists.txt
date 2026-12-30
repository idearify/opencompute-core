cmake_minimum_required(VERSION 3.16)
project(opencompute_core VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Place all shared libraries and executables together for easy runtime loading
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/lib")

if(MSVC)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
    add_compile_options(/W3)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# ---------------------------------------------------------------------------
# Core OpenCompute Core (OCC) Loader + Runtime + Compiler Pipeline Library
# ---------------------------------------------------------------------------
add_library(occ SHARED
    src/loader/dynlib.c
    src/loader/manifest_parser.c
    src/loader/plugin_loader.c
    src/runtime/ext_validator.c
    src/runtime/event_manager.c
    src/runtime/memory_pool.c
    src/runtime/capture_graph.c
    src/runtime/payload_router.c
    src/compiler/ir_vm.c
    src/compiler/pass_pipeline.c
)
target_include_directories(occ PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)
target_compile_definitions(occ PRIVATE OCC_BUILDING_SHARED)
if(UNIX)
    target_link_libraries(occ PRIVATE dl)
endif()

# ---------------------------------------------------------------------------
# Reference & Portable IR Plug-In Shared Libraries (zero hardcoded linkage)
# ---------------------------------------------------------------------------
add_library(occ_plugin_ref_cpu SHARED
    src/plugins/ref_cpu/ref_cpu_plugin.c
    src/compiler/ir_vm.c
)
target_include_directories(occ_plugin_ref_cpu PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

add_library(occ_plugin_portable_ir SHARED
    src/plugins/portable_ir/portable_ir_plugin.c
    src/compiler/ir_vm.c
)
target_include_directories(occ_plugin_portable_ir PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

add_library(occ_plugin_template SHARED
    src/plugins/plugin_template/plugin_template.c
)
target_include_directories(occ_plugin_template PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
)

# Generate declarative provider manifests with exact binary paths (forward slashes)
file(GENERATE
    OUTPUT "$<TARGET_FILE_DIR:occ>/manifests/ref_cpu.json"
    CONTENT "{\n  \"schema_version\": \"1.0.0\",\n  \"provider_id\": \"occ.ref_cpu\",\n  \"display_name\": \"OpenCompute Core Reference CPU Interpreter\",\n  \"abi_version\": 1,\n  \"library_path\": \"$<TARGET_FILE:occ_plugin_ref_cpu>\",\n  \"priority\": 200,\n  \"device_count_hint\": 1,\n  \"payload_formats\": [\"occ.ir.v1\"],\n  \"extensions\": [\n    { \"name\": \"occ.ext.ref_cpu\", \"version\": 1, \"tier\": \"EXT\" },\n    { \"name\": \"occ.ext.fp8_fp4\", \"version\": 1, \"tier\": \"EXP\" },\n    { \"name\": \"occ.ext.collectives\", \"version\": 1, \"tier\": \"EXP\" }\n  ],\n  \"tables\": [\n    { \"name\": \"math.linalg.v1\", \"version\": 1 },\n    { \"name\": \"comm.collective.v1\", \"version\": 1 }\n  ],\n  \"metadata\": {\n    \"conformance_profile\": \"OCC-Core-1.0\",\n    \"license\": \"Apache-2.0\"\n  }\n}\n"
)

file(GENERATE
    OUTPUT "$<TARGET_FILE_DIR:occ>/manifests/portable_ir.json"
    CONTENT "{\n  \"schema_version\": \"1.0.0\",\n  \"provider_id\": \"occ.portable_ir\",\n  \"display_name\": \"OpenCompute Core Portable IR Backend\",\n  \"abi_version\": 1,\n  \"library_path\": \"$<TARGET_FILE:occ_plugin_portable_ir>\",\n  \"priority\": 100,\n  \"device_count_hint\": 1,\n  \"payload_formats\": [\"occ.pir.v1\", \"occ.ir.v1\", \"occ.spirv.v1\"],\n  \"extensions\": [\n    { \"name\": \"occ.ext.portable_ir\", \"version\": 1, \"tier\": \"EXT\" },\n    { \"name\": \"occ.ext.async_dma\", \"version\": 1, \"tier\": \"EXP\" }\n  ],\n  \"tables\": [\n    { \"name\": \"math.linalg.v1\", \"version\": 1 }\n  ],\n  \"metadata\": {\n    \"conformance_profile\": \"OCC-Core-1.0\",\n    \"license\": \"Apache-2.0\"\n  }\n}\n"
)

# Ensure manifests are created after targets exist (CMake file(GENERATE) runs at generate time)
add_dependencies(occ occ_plugin_ref_cpu occ_plugin_portable_ir)

# ---------------------------------------------------------------------------
# Conformance Test Suite (CTest)
# ---------------------------------------------------------------------------
option(OCC_BUILD_TESTS "Build OCC conformance tests" ON)
if(OCC_BUILD_TESTS)
    enable_testing()

    function(occ_add_test TARGET_NAME SRC_FILE)
        add_executable(${TARGET_NAME} ${SRC_FILE})
        target_link_libraries(${TARGET_NAME} PRIVATE occ)
        target_compile_definitions(${TARGET_NAME} PRIVATE OCC_USING_SHARED)
        target_include_directories(${TARGET_NAME} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/include"
            "${CMAKE_CURRENT_SOURCE_DIR}/bindings/cpp"
        )
        add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
        set_tests_properties(${TARGET_NAME} PROPERTIES
            ENVIRONMENT "OCC_MANIFEST_DIRS=$<TARGET_FILE_DIR:occ>/manifests"
        )
    endfunction()

    occ_add_test(test_lifecycle              tests/conformance/core/test_lifecycle.c)
    occ_add_test(test_memory_and_execution   tests/conformance/core/test_memory_and_execution.c)
    occ_add_test(test_abi_and_pnext          tests/conformance/core/test_abi_and_pnext.c)
    occ_add_test(test_extensions_and_tables  tests/conformance/extensions/test_extensions_and_tables.c)
    occ_add_test(test_payload_fallback       tests/conformance/portability/test_payload_fallback.c)
    occ_add_test(test_cpp_binding            tests/conformance/test_cpp_binding.cpp)
endif()
