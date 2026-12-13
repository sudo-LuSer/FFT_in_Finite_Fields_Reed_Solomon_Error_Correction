cmake_minimum_required(VERSION 3.10)
project(ECC_ReedSolomon LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include_directories(include)

# MIPP is optional for the standalone build; when found it activates the
# explicit SIMD kernels. The scalar implementation remains available otherwise.
set(MIPP_INCLUDE_DIR "" CACHE PATH "Directory containing mipp.h")
if (NOT MIPP_INCLUDE_DIR)
    find_path(MIPP_INCLUDE_DIR mipp.h
        HINTS
            $ENV{MIPP_ROOT}
            $ENV{MIPP_ROOT}/include
            $ENV{AFF3CT_ROOT}/lib/MIPP/include
            $ENV{AFF3CT_ROOT}/lib/MIPP/src)
endif()

set(RS_SIMD_DEFINITIONS "")
if (MIPP_INCLUDE_DIR AND EXISTS "${MIPP_INCLUDE_DIR}/mipp.h")
    message(STATUS "MIPP found: ${MIPP_INCLUDE_DIR}")
    set(RS_SIMD_DEFINITIONS RS_USE_MIPP=1)
else()
    message(WARNING "MIPP not found: building the scalar fallback")
endif()

add_executable(RS_RUN
    src/main.cpp
    src/RS_Encoder.cpp
    src/RS_Decoder.cpp
    src/RS_tools.cpp)
if (MIPP_INCLUDE_DIR AND EXISTS "${MIPP_INCLUDE_DIR}/mipp.h")
    target_include_directories(RS_RUN PRIVATE "${MIPP_INCLUDE_DIR}")
    target_compile_definitions(RS_RUN PRIVATE ${RS_SIMD_DEFINITIONS})
endif()

include(CTest)
if (BUILD_TESTING)
    add_executable(RS_DECODER_TEST
        tests/RS_Decoder_SIMD_test.cpp
        src/RS_Encoder.cpp
        src/RS_Decoder.cpp
        src/RS_tools.cpp)
    target_include_directories(RS_DECODER_TEST PRIVATE include)
    if (MIPP_INCLUDE_DIR AND EXISTS "${MIPP_INCLUDE_DIR}/mipp.h")
        target_include_directories(RS_DECODER_TEST PRIVATE "${MIPP_INCLUDE_DIR}")
        target_compile_definitions(RS_DECODER_TEST PRIVATE ${RS_SIMD_DEFINITIONS})
    endif()
    add_test(NAME RS_DECODER_TEST COMMAND RS_DECODER_TEST)

    # Scalar baseline compiled from the identical source files, without RS_USE_MIPP.
    add_executable(RS_DECODER_TEST_SCALAR
        tests/RS_Decoder_SIMD_test.cpp
        src/RS_Encoder.cpp
        src/RS_Decoder.cpp
        src/RS_tools.cpp)
    target_include_directories(RS_DECODER_TEST_SCALAR PRIVATE include)
    add_test(NAME RS_DECODER_TEST_SCALAR COMMAND RS_DECODER_TEST_SCALAR)

    add_executable(RS_FIELD_ARITH_TEST
        tests/RS_Field_Arithmetic_test.cpp
        src/RS_tools.cpp)
    target_include_directories(RS_FIELD_ARITH_TEST PRIVATE include)
    if (MIPP_INCLUDE_DIR AND EXISTS "${MIPP_INCLUDE_DIR}/mipp.h")
        target_include_directories(RS_FIELD_ARITH_TEST PRIVATE "${MIPP_INCLUDE_DIR}")
        target_compile_definitions(RS_FIELD_ARITH_TEST PRIVATE ${RS_SIMD_DEFINITIONS})
    endif()
    add_test(NAME RS_FIELD_ARITH_TEST COMMAND RS_FIELD_ARITH_TEST)

    add_executable(RS_FIELD_ARITH_TEST_SCALAR
        tests/RS_Field_Arithmetic_test.cpp
        src/RS_tools.cpp)
    target_include_directories(RS_FIELD_ARITH_TEST_SCALAR PRIVATE include)
    add_test(NAME RS_FIELD_ARITH_TEST_SCALAR COMMAND RS_FIELD_ARITH_TEST_SCALAR)
endif()
