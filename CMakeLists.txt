cmake_minimum_required(VERSION 3.19)
option(KOOK_BRIDGE_BUILD_32BIT "Build the 32-bit plugin used by 32-bit SA-MP servers" OFF)
# Plain variable, not a cache entry: a cached copy would survive edits to
# this line and silently ship stale version numbers on every later bump.
set(KOOK_BRIDGE_VERSION "1.1.1")

if(NOT KOOK_BRIDGE_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
	message(FATAL_ERROR "KOOK_BRIDGE_VERSION must use MAJOR.MINOR.PATCH format (got '${KOOK_BRIDGE_VERSION}')")
endif()

if(KOOK_BRIDGE_BUILD_32BIT AND NOT WIN32)
	set(CMAKE_C_FLAGS_INIT "${CMAKE_C_FLAGS_INIT} -m32")
	set(CMAKE_CXX_FLAGS_INIT "${CMAKE_CXX_FLAGS_INIT} -m32")
endif()

project(kook-bridge LANGUAGES C CXX VERSION ${KOOK_BRIDGE_VERSION})
if(POLICY CMP0167)
	cmake_policy(SET CMP0167 OLD)
endif()
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

include(CTest)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Sources are UTF-8 (Chinese comments/strings); without this MSVC assumes the
# system codepage (GBK on zh-CN Windows) and spam-warns C4819.
if(MSVC)
	add_compile_options(/utf-8 /bigobj)
endif()

configure_file(
	"${CMAKE_CURRENT_SOURCE_DIR}/src/version.hpp.in"
	"${CMAKE_CURRENT_BINARY_DIR}/version.hpp"
	@ONLY
)

option(KOOK_BRIDGE_STATIC_DEPS "Prefer static OpenSSL/Boost libraries" OFF)
set(KOOK_BRIDGE_OMP_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/omp-sdk" CACHE PATH
	"Path to the open.mp SDK checkout (contains CMakeLists.txt)")
set(KOOK_BRIDGE_SAMP_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/samp-sdk" CACHE PATH
	"Path to the SA-MP/open.mp AMX SDK root (contains amx/amx.h)")

if(MSVC)
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
	add_compile_definitions(
		BOOST_ALL_NO_LIB
		_CRT_SECURE_NO_WARNINGS
		NOMINMAX
		_WIN32_WINNT=0x0601
		_SCL_SECURE_NO_WARNINGS
	)
elseif(UNIX)
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fvisibility=hidden")
	set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -fvisibility=hidden")
	if(KOOK_BRIDGE_STATIC_DEPS)
		set(CMAKE_FIND_LIBRARY_SUFFIXES ".a")
		add_link_options("-static-libgcc" "-static-libstdc++")
	endif()
endif()

if(KOOK_BRIDGE_STATIC_DEPS)
	find_path(OPENSSL_INCLUDE_DIR NAMES openssl/ssl.h HINTS "${OPENSSL_ROOT_DIR}" PATH_SUFFIXES include)
	find_library(OPENSSL_SSL_LIBRARY NAMES ssl HINTS "${OPENSSL_ROOT_DIR}" PATH_SUFFIXES lib)
	find_library(OPENSSL_CRYPTO_LIBRARY NAMES crypto HINTS "${OPENSSL_ROOT_DIR}" PATH_SUFFIXES lib)
	if(NOT OPENSSL_INCLUDE_DIR OR NOT OPENSSL_SSL_LIBRARY OR NOT OPENSSL_CRYPTO_LIBRARY)
		message(FATAL_ERROR "KOOK_BRIDGE_STATIC_DEPS requires OpenSSL headers and static libssl/libcrypto archives")
	endif()
else()
	set(OPENSSL_USE_STATIC_LIBS OFF)
	set(OPENSSL_MSVC_STATIC_RT ON)
	find_package(OpenSSL REQUIRED)
endif()

set(Boost_USE_STATIC_LIBS ${KOOK_BRIDGE_STATIC_DEPS})
set(Boost_USE_MULTITHREADED ON)
set(Boost_USE_STATIC_RUNTIME OFF)
find_package(Boost 1.70 REQUIRED COMPONENTS system)

if(NOT KOOK_BRIDGE_SAMP_SDK_DIR)
	find_path(KOOK_BRIDGE_SAMP_SDK_DIR amx/amx.h)
endif()
if(NOT KOOK_BRIDGE_SAMP_SDK_DIR)
	message(FATAL_ERROR "Could not find the AMX SDK. Set KOOK_BRIDGE_SAMP_SDK_DIR to a directory containing amx/amx.h.")
endif()

if(NOT EXISTS "${KOOK_BRIDGE_OMP_SDK_DIR}/CMakeLists.txt")
	message(FATAL_ERROR "Could not find the open.mp SDK. Set KOOK_BRIDGE_OMP_SDK_DIR to an open.mp SDK checkout.")
endif()

add_subdirectory("${KOOK_BRIDGE_OMP_SDK_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/omp-sdk")

include_directories(
	${CMAKE_CURRENT_SOURCE_DIR}
	${CMAKE_CURRENT_SOURCE_DIR}/src
	${CMAKE_CURRENT_SOURCE_DIR}/third_party
	${CMAKE_CURRENT_BINARY_DIR}
	${KOOK_BRIDGE_SAMP_SDK_DIR}
	${Boost_INCLUDE_DIRS}
	${OPENSSL_INCLUDE_DIR}
)

# One shared library exports both the open.mp component entry point and the
# classic SA-MP plugin entry points.
add_library(kook-bridge SHARED
	src/main.cpp
	src/samp-main.cpp
	src/samp-amx.cpp
	src/samp-config.cpp
	src/samp-pawn.cpp
	src/kook-component.cpp
	src/kook-websocket.cpp
	src/kook-gateway-session.cpp
	src/kook-tls.cpp
	src/kook-http.cpp
	src/kook-log.cpp
	src/kook-bot.cpp
	src/kook-event-parser.cpp
	src/kook-card-builder.cpp
	src/natives-common.cpp
	src/kook-image.cpp
	src/natives.cpp
	src/utils.cpp
)

target_compile_definitions(kook-bridge PRIVATE
	HAVE_STDINT_H=1
	PAWN_CELL_SIZE=32
)

# std::thread backing for the REST worker and websocket threads.
find_package(Threads REQUIRED)
target_link_libraries(kook-bridge PRIVATE Threads::Threads)

if(WIN32)
	target_sources(kook-bridge PRIVATE src/plugin.def)
endif()

target_link_libraries(kook-bridge PRIVATE
	OMP-SDK
	${Boost_LIBRARIES}
)

if(KOOK_BRIDGE_STATIC_DEPS)
	target_link_libraries(kook-bridge PRIVATE
		${OPENSSL_SSL_LIBRARY}
		${OPENSSL_CRYPTO_LIBRARY}
	)
else()
	target_link_libraries(kook-bridge PRIVATE
		OpenSSL::SSL
		OpenSSL::Crypto
	)
endif()

if(WIN32)
	target_link_libraries(kook-bridge PRIVATE ws2_32 crypt32)
	set_target_properties(kook-bridge PROPERTIES PREFIX "")
endif()

if(UNIX)
	target_link_libraries(kook-bridge PRIVATE pthread)
	set_target_properties(kook-bridge PROPERTIES PREFIX "")
endif()

# Generated Pawn include with the real version number.
configure_file(
	"${CMAKE_CURRENT_SOURCE_DIR}/kook-bridge.inc"
	"${CMAKE_CURRENT_BINARY_DIR}/pawno/include/kook-bridge.inc"
	@ONLY
)

if(BUILD_TESTING)
	if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/gateway-session-tests.cpp")
		add_executable(kook-gateway-session-tests tests/gateway-session-tests.cpp src/kook-gateway-session.cpp)
		target_include_directories(kook-gateway-session-tests PRIVATE src third_party)
		add_test(NAME kook-gateway-session COMMAND kook-gateway-session-tests)
	endif()

	if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/event-parser-tests.cpp")
		add_executable(kook-event-parser-tests tests/event-parser-tests.cpp src/kook-event-parser.cpp)
		target_include_directories(kook-event-parser-tests PRIVATE src third_party)
		add_test(NAME kook-event-parser COMMAND kook-event-parser-tests)
	endif()

	if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/card-builder-tests.cpp")
		add_executable(kook-card-builder-tests tests/card-builder-tests.cpp src/kook-card-builder.cpp)
		target_include_directories(kook-card-builder-tests PRIVATE src third_party)
		add_test(NAME kook-card-builder COMMAND kook-card-builder-tests)
	endif()
endif()
