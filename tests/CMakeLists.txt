cmake_minimum_required(VERSION 3.16)
project(beidconnect_tests LANGUAGES CXX)

option(BEIDCONNECT_WITH_OPENSSL "Enable OpenSSL signature verification tests if OpenSSL is available" ON)
option(BEIDCONNECT_ENABLE_UNFIXED_BUG_TESTS "Enable tests that currently fail or trigger UB/hangs in unpatched common/" OFF)

# ---------------------------------------------------------------------------
# Dependencies
# ---------------------------------------------------------------------------

# Boost headers (avoid deprecated FindBoost module / CMP0167 on CMake 3.30+)
find_package(Boost CONFIG QUIET)
if(TARGET Boost::headers)
    set(BEIDCONNECT_BOOST_TARGET Boost::headers)
else()
    find_path(BOOST_INCLUDE_DIR
        NAMES boost/property_tree/ptree.hpp
        HINTS
            /opt/homebrew/opt/boost/include
            /opt/homebrew/include
            /usr/local/include
    )
    if(NOT BOOST_INCLUDE_DIR)
        message(FATAL_ERROR "Could not find Boost headers (boost/property_tree/ptree.hpp). Set BOOST_INCLUDE_DIR or install Boost.")
    endif()
    add_library(beidconnect_boost_headers INTERFACE)
    target_include_directories(beidconnect_boost_headers INTERFACE "${BOOST_INCLUDE_DIR}")
    set(BEIDCONNECT_BOOST_TARGET beidconnect_boost_headers)
endif()

# Platform PC/SC
if(APPLE)
    find_library(PCSC_LIBRARIES PCSC REQUIRED)
elseif(WIN32)
    set(PCSC_LIBRARIES winscard)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(PCSC REQUIRED IMPORTED_TARGET libpcsclite)
    set(PCSC_LIBRARIES PkgConfig::PCSC)
endif()

# Optional OpenSSL
set(BEIDCONNECT_HAS_OPENSSL OFF)
if(BEIDCONNECT_WITH_OPENSSL)
    if(APPLE AND NOT OPENSSL_ROOT_DIR)
        foreach(_ossl_hint
            /opt/homebrew/opt/openssl@4
            /opt/homebrew/opt/openssl@3
            /opt/homebrew/opt/openssl
            /usr/local/opt/openssl)
            if(EXISTS "${_ossl_hint}")
                set(OPENSSL_ROOT_DIR "${_ossl_hint}")
                break()
            endif()
        endforeach()
    endif()
    find_package(OpenSSL QUIET)
    if(OpenSSL_FOUND)
        set(BEIDCONNECT_HAS_OPENSSL ON)
        message(STATUS "BeIDConnect tests: OpenSSL found (${OPENSSL_VERSION}), enabling WITH_OPENSSL=1")
    else()
        message(STATUS "BeIDConnect tests: OpenSSL not found, building without WITH_OPENSSL")
    endif()
endif()

# GoogleTest (find_package with FetchContent fallback)
if(APPLE AND EXISTS "/opt/homebrew/opt/googletest")
    list(APPEND CMAKE_PREFIX_PATH "/opt/homebrew/opt/googletest")
endif()
find_package(GTest CONFIG QUIET)
if(NOT GTest_FOUND)
    message(STATUS "GTest not found locally; fetching GoogleTest via FetchContent")
    include(FetchContent)
    FetchContent_Declare(
        googletest
        URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

# ---------------------------------------------------------------------------
# Common libraries (compiled at current gnu++14 standard until rewrite)
# ---------------------------------------------------------------------------

set(COMMON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../common")

set(COMMON_CORE_SOURCES
    "${COMMON_DIR}/asn1.cpp"
    "${COMMON_DIR}/BEIDCard.cpp"
    "${COMMON_DIR}/CardFactory.cpp"
    "${COMMON_DIR}/CardReader.cpp"
    "${COMMON_DIR}/CertChainRequestHandler.cpp"
    "${COMMON_DIR}/comm.cpp"
    "${COMMON_DIR}/crypto.cpp"
    "${COMMON_DIR}/debughelper.cpp"
    "${COMMON_DIR}/hash.cpp"
    "${COMMON_DIR}/IDRequestHandler.cpp"
    "${COMMON_DIR}/log.cpp"
    "${COMMON_DIR}/native.cpp"
    "${COMMON_DIR}/ReaderList.cpp"
    "${COMMON_DIR}/Request.cpp"
    "${COMMON_DIR}/RequestHandler.cpp"
    "${COMMON_DIR}/setup.cpp"
    "${COMMON_DIR}/SignRequestHandler.cpp"
    "${COMMON_DIR}/UserCertsRequestHandler.cpp"
    "${COMMON_DIR}/util.cpp"
    "${COMMON_DIR}/VersionRequestHandler.cpp"
    "${COMMON_DIR}/VirtualCard.cpp"
    "${COMMON_DIR}/VirtualReader.cpp"
    "${COMMON_DIR}/x509Util.cpp"
)

function(configure_common_library target_name)
    set_target_properties(${target_name} PROPERTIES
        CXX_STANDARD 14
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS ON
    )
    target_include_directories(${target_name} PUBLIC
        "${COMMON_DIR}"
        "${CMAKE_CURRENT_SOURCE_DIR}/support"
    )
    target_compile_definitions(${target_name} PUBLIC LOG_INFO=1)
    target_link_libraries(${target_name} PUBLIC
        ${BEIDCONNECT_BOOST_TARGET}
        ${PCSC_LIBRARIES}
    )
    if(BEIDCONNECT_HAS_OPENSSL)
        target_compile_definitions(${target_name} PUBLIC WITH_OPENSSL=1)
        target_link_libraries(${target_name} PUBLIC OpenSSL::Crypto)
    endif()
endfunction()

add_library(beidconnect_common STATIC
    ${COMMON_CORE_SOURCES}
    "${COMMON_DIR}/SCard.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/support/debug_test_globals.cpp"
)
configure_common_library(beidconnect_common)

add_library(beidconnect_common_mock_scard STATIC
    ${COMMON_CORE_SOURCES}
    "${CMAKE_CURRENT_SOURCE_DIR}/support/FakeSCard.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/support/debug_test_globals.cpp"
)
configure_common_library(beidconnect_common_mock_scard)

# ---------------------------------------------------------------------------
# Test executables (compiled with C++20)
# ---------------------------------------------------------------------------

enable_testing()
include(GoogleTest)

function(configure_test_target target_name)
    set_target_properties(${target_name} PROPERTIES
        CXX_STANDARD 20
        CXX_STANDARD_REQUIRED ON
        CXX_EXTENSIONS OFF
    )
    if(BEIDCONNECT_ENABLE_UNFIXED_BUG_TESTS)
        target_compile_definitions(${target_name} PRIVATE BEIDCONNECT_ENABLE_UNFIXED_BUG_TESTS=1)
    endif()
    gtest_discover_tests(${target_name})
endfunction()

add_executable(beidconnect_unit_tests
    test_util.cpp
    test_hash.cpp
    test_asn1.cpp
    test_x509_crypto.cpp
    test_apdu_scard_exceptions.cpp
    test_cards.cpp
    test_comm_setup_log.cpp
)
target_link_libraries(beidconnect_unit_tests PRIVATE
    beidconnect_common
    GTest::gtest_main
)
configure_test_target(beidconnect_unit_tests)

add_executable(beidconnect_handler_tests
    test_request_handlers.cpp
)
target_link_libraries(beidconnect_handler_tests PRIVATE
    beidconnect_common_mock_scard
    GTest::gtest_main
)
configure_test_target(beidconnect_handler_tests)
