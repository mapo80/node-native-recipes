# One source list for every target. Only packaging and linking differ below.
cmake_minimum_required(VERSION 3.24)
project(image_addon LANGUAGES C CXX)

option(IMAGE_SANITIZE "Build with address and undefined behaviour sanitizers" OFF)
get_filename_component(repository "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)

# Reuse the repository's pins. The archive is downloaded once and checked on every configuration.
file(STRINGS "${repository}/runtime/versions.sh" pins REGEX "^(NODE_API_HEADERS|HEADERS_SHA256)=")
foreach(pin IN LISTS pins)
  string(REGEX MATCH "^([A-Z0-9_]+)=(.+)$" ignored "${pin}")
  set(${CMAKE_MATCH_1} "${CMAKE_MATCH_2}")
endforeach()
set(archive "${repository}/.build/node-api-headers-${NODE_API_HEADERS}.tgz")
file(DOWNLOAD "https://registry.npmjs.org/node-api-headers/-/node-api-headers-${NODE_API_HEADERS}.tgz" "${archive}"
     EXPECTED_HASH SHA256=${HEADERS_SHA256} TLS_VERIFY ON)
file(ARCHIVE_EXTRACT INPUT "${archive}" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}/headers"
     PATTERNS "package/include/*" "package/def/*" "package/LICENSE")
set(headers "${CMAKE_CURRENT_BINARY_DIR}/headers/package")

# Android, iOS and Windows linkers want to know where Node-API comes from. Names are enough. No runtime is linked in.
file(STRINGS "${headers}/def/js_native_api.def" names REGEX "^(napi|node_api)_[a-z0-9_]+$")
file(STRINGS "${headers}/def/node_api.def" more REGEX "^(napi|node_api)_[a-z0-9_]+$")
list(APPEND names ${more})
list(REMOVE_DUPLICATES names)
list(LENGTH names known)
if(known LESS 100)
  message(FATAL_ERROR "Only ${known} Node-API names found in the header package")
endif()
set(stub "${CMAKE_CURRENT_BINARY_DIR}/stub")

add_library(image_core OBJECT core/image.cpp)
if(IOS)
  add_library(image_addon SHARED binding.cpp)
else()
  add_library(image_addon MODULE binding.cpp)
endif()
target_link_libraries(image_addon PRIVATE image_core)
target_compile_definitions(image_addon PRIVATE NAPI_VERSION=8)
target_include_directories(image_addon SYSTEM PRIVATE "${headers}/include")
set_target_properties(image_core image_addon PROPERTIES
  CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF
  CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON POSITION_INDEPENDENT_CODE ON
  MSVC_RUNTIME_LIBRARY MultiThreaded)
foreach(part image_core image_addon)
  # Fused multiply-add changes the last bits of a product. Every target must produce the same bytes.
  if(MSVC)
    target_compile_options(${part} PRIVATE /W4 /fp:precise /EHsc)
  else()
    target_compile_options(${part} PRIVATE -Wall -Wextra -ffp-contract=off)
  endif()
  if(IMAGE_SANITIZE)
    target_compile_options(${part} PRIVATE -fsanitize=address,undefined -fno-sanitize-recover=all -g)
  endif()
endforeach()
if(IMAGE_SANITIZE)
  target_link_options(image_addon PRIVATE -fsanitize=address,undefined)
endif()

if(IOS)
  if(CMAKE_OSX_SYSROOT MATCHES "[Ss]imulator")
    set(slice arm64-ios-simulator)
    set(platform iPhoneSimulator)
  else()
    set(slice arm64-ios)
    set(platform iPhoneOS)
  endif()
  list(TRANSFORM names PREPEND _ OUTPUT_VARIABLE symbols)
  list(JOIN symbols ", " symbols)
  file(WRITE "${stub}/NodeMobile.framework/NodeMobile.tbd"
"--- !tapi-tbd
tbd-version: 4
targets: [ ${slice} ]
install-name: '@rpath/NodeMobile.framework/NodeMobile'
exports:
  - targets: [ ${slice} ]
    symbols: [ ${symbols} ]
...
")
  target_link_options(image_addon PRIVATE "-F${stub}" "SHELL:-framework NodeMobile" -Wl,-dead_strip)
  set_target_properties(image_addon PROPERTIES OUTPUT_NAME Image FRAMEWORK ON
    MACOSX_FRAMEWORK_INFO_PLIST "${CMAKE_CURRENT_SOURCE_DIR}/ios/Info.plist.in" INSTALL_NAME_DIR @rpath BUILD_WITH_INSTALL_NAME_DIR ON)
elseif(APPLE)
  # The executable that loads the bundle provides Node-API.
  target_link_options(image_addon PRIVATE "SHELL:-undefined dynamic_lookup" -Wl,-dead_strip)
  set_target_properties(image_addon PROPERTIES PREFIX "" OUTPUT_NAME image SUFFIX .node)
elseif(ANDROID)
  list(TRANSFORM names REPLACE "(.+)" "void \\1(void) {}" OUTPUT_VARIABLE bodies)
  list(JOIN bodies "\n" bodies)
  file(WRITE "${stub}/node.c" "${bodies}\n")
  add_library(node_stub SHARED "${stub}/node.c")
  set_target_properties(node_stub PROPERTIES OUTPUT_NAME node LIBRARY_OUTPUT_DIRECTORY "${stub}")
  target_link_libraries(image_addon PRIVATE node_stub)
  # Android 15 and later can use 16 KB memory pages.
  target_link_options(image_addon PRIVATE -Wl,-z,max-page-size=16384 -Wl,-soname,libimage.so -Wl,--exclude-libs,ALL -s)
  set_target_properties(image_addon PROPERTIES PREFIX lib OUTPUT_NAME image SUFFIX .so)
elseif(WIN32)
  list(JOIN names "\n" exports)
  file(WRITE "${stub}/node.def" "NAME node.exe\nEXPORTS\n${exports}\n")
  # Resolve Node-API when first used, from the running executable whatever its file name is.
  target_sources(image_addon PRIVATE windows/host.cpp)
  if(MSVC)
    execute_process(COMMAND "${CMAKE_AR}" /nologo "/def:${stub}/node.def" /machine:x64 "/out:${stub}/node.lib" COMMAND_ERROR_IS_FATAL ANY)
    target_link_libraries(image_addon PRIVATE "${stub}/node.lib" delayimp)
    target_link_options(image_addon PRIVATE /DELAYLOAD:node.exe)
  else()
    execute_process(COMMAND "${CMAKE_DLLTOOL}" -m i386:x86-64 -d "${stub}/node.def" -y "${stub}/libnode.a" COMMAND_ERROR_IS_FATAL ANY)
    target_link_libraries(image_addon PRIVATE "${stub}/libnode.a" delayimp)
    target_link_options(image_addon PRIVATE -static -s)
  endif()
  set_target_properties(image_addon PROPERTIES PREFIX "" OUTPUT_NAME image SUFFIX .node)
else()
  # Leave Node-API undefined for the executable and carry the C++ runtime inside the library.
  target_link_options(image_addon PRIVATE -static-libstdc++ -static-libgcc -Wl,--exclude-libs,ALL)
  if(NOT IMAGE_SANITIZE)
    target_link_options(image_addon PRIVATE -s)
  endif()
  set_target_properties(image_addon PROPERTIES PREFIX "" OUTPUT_NAME image SUFFIX .node)
endif()
