cmake_minimum_required(VERSION 3.22)
project(LINK VERSION 0.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
option(LINK_ASAN "Enable AddressSanitizer on supported compilers" OFF)
option(LINK_OPENXR "Build Windows PC VR support with the bundled OpenXR loader" ON)
if(WIN32 OR ANDROID)
  set(LINK_VOICE_DEFAULT ON)
else()
  set(LINK_VOICE_DEFAULT OFF)
endif()
option(LINK_VOICE "Build native Opus / WebRTC voice chat" ${LINK_VOICE_DEFAULT})
find_package(Threads REQUIRED)

add_library(link_core
  native/src/aim.cpp native/src/frustum.cpp native/src/interaction.cpp native/src/bookmarks.cpp native/src/vr_browser.cpp native/src/vehicle.cpp native/src/connection.cpp native/src/core.cpp native/src/text.cpp native/src/loader.cpp native/src/model.cpp native/src/lighting.cpp native/src/environment.cpp
  native/src/vr.cpp native/src/particles.cpp native/src/script.cpp native/src/runtime.cpp native/src/navigation.cpp native/src/walk.cpp native/src/remote.cpp native/src/shared.cpp)
target_include_directories(link_core PUBLIC native/include)
target_link_libraries(link_core PUBLIC Threads::Threads)
if(WIN32)
  target_link_libraries(link_core PUBLIC ws2_32)
endif()
if(MSVC)
  target_compile_options(link_core PUBLIC /W4 /utf-8 /permissive- /EHsc)
else()
  target_compile_options(link_core PUBLIC -Wall -Wextra -Wpedantic)
endif()
if(LINK_ASAN)
  if(MSVC)
    target_compile_options(link_core PUBLIC /fsanitize=address /Zi)
    target_link_options(link_core PUBLIC /INCREMENTAL:NO)
  else()
    target_compile_options(link_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(link_core PUBLIC -fsanitize=address,undefined)
  endif()
endif()

if(LINK_VOICE)
  include(cmake/LinkVoice.cmake)
  add_library(link_voice STATIC native/src/voice.cpp)
  target_link_libraries(link_voice PUBLIC link_core PRIVATE link_voice_deps)
  target_compile_definitions(link_voice PUBLIC LINK_HAS_VOICE=1)
else()
  add_library(link_voice STATIC native/src/voice_stub.cpp)
  target_link_libraries(link_voice PUBLIC link_core)
  target_compile_definitions(link_voice PUBLIC LINK_HAS_VOICE=0)
endif()
set_target_properties(link_voice PROPERTIES POSITION_INDEPENDENT_CODE ON)

# Android reuses the bounded language/runtime and owns an EGL/GLES/OpenXR host.
if(ANDROID)
  enable_language(C)
  set(CMAKE_POSITION_INDEPENDENT_CODE ON)
  set_target_properties(link_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
  # NDK r27 ships stop_token/jthread behind this header feature gate.
  target_compile_definitions(link_core PUBLIC _LIBCPP_ENABLE_EXPERIMENTAL)
  set(BUILD_LOADER ON CACHE BOOL "" FORCE)
  set(DYNAMIC_LOADER OFF CACHE BOOL "" FORCE)
  set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
  set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(BUILD_SDK_TESTS OFF CACHE BOOL "" FORCE)
  set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
  set(BUILD_ALL_EXTENSIONS OFF CACHE BOOL "" FORCE)
  set(BUILD_WITH_SYSTEM_JSONCPP OFF CACHE BOOL "" FORCE)
  add_subdirectory(third_party/openxr-sdk openxr-sdk EXCLUDE_FROM_ALL)
  add_library(link_native_glue STATIC "${ANDROID_NDK}/sources/android/native_app_glue/android_native_app_glue.c")
  target_include_directories(link_native_glue PUBLIC "${ANDROID_NDK}/sources/android/native_app_glue")
  add_library(link_quest SHARED android/native/quest_main.cpp android/native/quest_world.cpp android/native/quest_xr.cpp android/native/quest_renderer.cpp android/native/quest_voice.cpp)
  target_include_directories(link_quest PRIVATE third_party/openxr-sdk/include android/native)
  target_compile_definitions(link_quest PRIVATE XR_USE_PLATFORM_ANDROID XR_USE_GRAPHICS_API_OPENGL_ES)
  target_link_libraries(link_quest PRIVATE link_core link_voice link_native_glue openxr_loader android log EGL GLESv3 jnigraphics)
  target_link_options(link_quest PRIVATE "-Wl,-u,ANativeActivity_onCreate" "-Wl,-z,max-page-size=16384")
  return()
endif()

if(WIN32)
  if(LINK_OPENXR)
    set(BUILD_LOADER ON CACHE BOOL "" FORCE)
    set(DYNAMIC_LOADER OFF CACHE BOOL "" FORCE)
    set(BUILD_API_LAYERS OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(BUILD_SDK_TESTS OFF CACHE BOOL "" FORCE)
    set(BUILD_CONFORMANCE_TESTS OFF CACHE BOOL "" FORCE)
    set(BUILD_ALL_EXTENSIONS OFF CACHE BOOL "" FORCE)
    set(BUILD_WITH_SYSTEM_JSONCPP OFF CACHE BOOL "" FORCE)
    add_subdirectory(third_party/openxr-sdk openxr-sdk EXCLUDE_FROM_ALL)
    add_library(link_xr native/src/xr.cpp)
    target_link_libraries(link_xr PUBLIC link_core PRIVATE openxr_loader opengl32)
    target_compile_definitions(link_xr PUBLIC LINK_HAS_OPENXR=1 PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
  else()
    add_library(link_xr native/src/xr_stub.cpp)
    target_link_libraries(link_xr PUBLIC link_core)
  endif()
  add_executable(LINK native/src/vr_browser_renderer.cpp native/src/connection_renderer.cpp native/src/desktop.cpp native/src/textures.cpp native/src/model_renderer.cpp)
  target_compile_definitions(LINK PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN _WIN32_WINNT=0x0A00)
  target_link_libraries(LINK PRIVATE link_core link_voice link_xr opengl32 gdi32 user32 comctl32 shell32 windowscodecs ole32)
  add_custom_command(TARGET LINK POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/native/worlds" "$<TARGET_FILE_DIR:LINK>/worlds"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/NOTICE" "${CMAKE_SOURCE_DIR}/ASSET_LICENSE.md"
      "$<TARGET_FILE_DIR:LINK>"
    VERBATIM)
  add_custom_command(TARGET LINK POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:LINK>/licenses/cgltf"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/cgltf/LICENSE" "$<TARGET_FILE_DIR:LINK>/licenses/cgltf/LICENSE"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/cgltf/SOURCE.json" "$<TARGET_FILE_DIR:LINK>/licenses/cgltf/SOURCE.json"
    VERBATIM)
  add_custom_command(TARGET LINK POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:LINK>/licenses/stb_image"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/stb_image/LICENSE" "$<TARGET_FILE_DIR:LINK>/licenses/stb_image/LICENSE"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/stb_image/SOURCE.json" "$<TARGET_FILE_DIR:LINK>/licenses/stb_image/SOURCE.json"
    VERBATIM)
  if(LINK_OPENXR)
    add_custom_command(TARGET LINK POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:LINK>/licenses/openxr"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/openxr-sdk/LICENSE" "$<TARGET_FILE_DIR:LINK>/licenses/openxr/LICENSE"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/openxr-sdk/src/external/jsoncpp/LICENSE" "$<TARGET_FILE_DIR:LINK>/licenses/openxr/jsoncpp-LICENSE"
      COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/third_party/openxr-sdk/LINK_UPSTREAM.json" "$<TARGET_FILE_DIR:LINK>/licenses/openxr/LINK_UPSTREAM.json"
      VERBATIM)
  endif()
  add_custom_command(TARGET LINK POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/third_party/voice-notices" "$<TARGET_FILE_DIR:LINK>/licenses/voice"
    VERBATIM)
  add_custom_target(link_worlds ALL COMMAND ${CMAKE_COMMAND} -E copy_directory
    "${CMAKE_SOURCE_DIR}/native/worlds" "$<TARGET_FILE_DIR:LINK>/worlds"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      "${CMAKE_SOURCE_DIR}/LICENSE" "${CMAKE_SOURCE_DIR}/NOTICE" "${CMAKE_SOURCE_DIR}/ASSET_LICENSE.md"
      "$<TARGET_FILE_DIR:LINK>"
    DEPENDS LINK COMMENT "Synchronizing local worlds, photographs, and license notices"
    VERBATIM)
endif()

enable_testing()
if(LINK_VOICE)
  add_executable(link_voice_probe native/tests/voice_probe.cpp)
  target_link_libraries(link_voice_probe PRIVATE link_voice)
endif()
option(LINK_QUEST_RENDERER_TESTS "Test GLES renderer with a real surfaceless Mesa context" OFF)
if(UNIX AND NOT APPLE AND LINK_QUEST_RENDERER_TESTS)
  find_path(LINK_GLES_INCLUDE_DIR GLES3/gl3.h REQUIRED)
  find_library(LINK_EGL_LIBRARY NAMES EGL libEGL.so.1 REQUIRED)
  find_library(LINK_GLES_LIBRARY NAMES GLESv2 GL libGLESv2.so.2 libGL.so.1 REQUIRED)
  add_executable(link_quest_renderer_tests native/tests/quest_renderer_tests.cpp android/native/quest_renderer.cpp)
  target_include_directories(link_quest_renderer_tests PRIVATE android/native "${LINK_GLES_INCLUDE_DIR}")
  target_link_libraries(link_quest_renderer_tests PRIVATE link_core "${LINK_EGL_LIBRARY}" "${LINK_GLES_LIBRARY}")
  add_test(NAME link_quest_gles_renderer COMMAND link_quest_renderer_tests "${CMAKE_BINARY_DIR}/quest-renderer-report.json")
  set_tests_properties(link_quest_gles_renderer PROPERTIES TIMEOUT 30 ENVIRONMENT "LIBGL_ALWAYS_SOFTWARE=1;EGL_PLATFORM=surfaceless")
endif()
add_executable(link_number_tests native/tests/number_tests.cpp)
target_include_directories(link_number_tests PRIVATE native/include)
if(UNIX)
  target_compile_definitions(link_number_tests PRIVATE LINK_TEST_C_LOCALE_DECIMAL)
endif()
add_test(NAME link_decimal_portability COMMAND link_number_tests)
set_tests_properties(link_decimal_portability PROPERTIES TIMEOUT 10)
add_executable(link_vr_browser_tests native/tests/vr_browser_tests.cpp)
target_link_libraries(link_vr_browser_tests PRIVATE link_core)
add_test(NAME link_vr_browser_model COMMAND link_vr_browser_tests)
set_tests_properties(link_vr_browser_model PROPERTIES TIMEOUT 30)
add_executable(link_vehicle_tests native/tests/vehicle_tests.cpp)
target_link_libraries(link_vehicle_tests PRIVATE link_core)
target_compile_definitions(link_vehicle_tests PRIVATE LINK_SOURCE_DIR="${CMAKE_SOURCE_DIR}/native")
add_test(NAME link_vehicle_dynamics COMMAND link_vehicle_tests)
set_tests_properties(link_vehicle_dynamics PROPERTIES TIMEOUT 30)
add_executable(link_connection_tests native/tests/connection_tests.cpp)
target_link_libraries(link_connection_tests PRIVATE link_core)
add_test(NAME link_connection_timeline COMMAND link_connection_tests)
set_tests_properties(link_connection_timeline PROPERTIES TIMEOUT 30)
add_executable(link_nexus_tests native/tests/nexus_tests.cpp)
target_link_libraries(link_nexus_tests PRIVATE link_core)
target_compile_definitions(link_nexus_tests PRIVATE LINK_SOURCE_DIR="${CMAKE_SOURCE_DIR}/native")
add_test(NAME link_nexus_world COMMAND link_nexus_tests)
set_tests_properties(link_nexus_world PROPERTIES TIMEOUT 30)
add_executable(link_lighting_tests native/tests/lighting_tests.cpp)
target_link_libraries(link_lighting_tests PRIVATE link_core)
add_test(NAME link_lighting_contract COMMAND link_lighting_tests)
set_tests_properties(link_lighting_contract PROPERTIES TIMEOUT 30)
add_executable(link_environment_tests native/tests/environment_tests.cpp)
target_link_libraries(link_environment_tests PRIVATE link_core)
add_test(NAME link_hdr_environment COMMAND link_environment_tests)
set_tests_properties(link_hdr_environment PROPERTIES TIMEOUT 30)
add_executable(link_model_tests native/tests/model_tests.cpp)
target_link_libraries(link_model_tests PRIVATE link_core)
add_test(NAME link_models COMMAND link_model_tests)
set_tests_properties(link_models PROPERTIES TIMEOUT 30)
add_executable(link_model_runtime_tests native/tests/model_runtime_tests.cpp)
target_link_libraries(link_model_runtime_tests PRIVATE link_core)
add_test(NAME link_model_runtime COMMAND link_model_runtime_tests)
set_tests_properties(link_model_runtime PROPERTIES TIMEOUT 30)
add_executable(link_shared_runtime_tests native/tests/shared_runtime_tests.cpp)
target_link_libraries(link_shared_runtime_tests PRIVATE link_core)
add_test(NAME link_shared_runtime COMMAND link_shared_runtime_tests)
set_tests_properties(link_shared_runtime PROPERTIES TIMEOUT 30)
add_executable(link_shared_world_probe native/tests/shared_world_probe.cpp)
target_link_libraries(link_shared_world_probe PRIVATE link_core)
add_executable(link_magic_world_probe native/tests/magic_world_probe.cpp)
target_link_libraries(link_magic_world_probe PRIVATE link_core)
add_executable(link_npc_travel_probe native/tests/npc_travel_probe.cpp)
target_link_libraries(link_npc_travel_probe PRIVATE link_core)
add_executable(link_resource_cache_probe native/tests/resource_cache_probe.cpp)
target_link_libraries(link_resource_cache_probe PRIVATE link_core)
add_executable(link_shared_probe native/tests/shared_probe.cpp)
target_link_libraries(link_shared_probe PRIVATE link_core)
add_executable(link_aim_tests native/tests/aim_tests.cpp)
target_link_libraries(link_aim_tests PRIVATE link_core)
add_test(NAME link_spell_aim COMMAND link_aim_tests)
add_executable(link_interaction_tests native/tests/interaction_tests.cpp)
target_link_libraries(link_interaction_tests PRIVATE link_core)
add_test(NAME link_ui_interaction COMMAND link_interaction_tests)
set_tests_properties(link_ui_interaction PROPERTIES TIMEOUT 30)
add_executable(link_frustum_tests native/tests/frustum_tests.cpp)
target_link_libraries(link_frustum_tests PRIVATE link_core)
add_test(NAME link_frustum_culling COMMAND link_frustum_tests)
set_tests_properties(link_frustum_culling PROPERTIES TIMEOUT 30)


add_executable(link_vr_tests native/tests/vr_tests.cpp)
target_link_libraries(link_vr_tests PRIVATE link_core)
target_compile_definitions(link_vr_tests PRIVATE LINK_SOURCE_DIR="${CMAKE_SOURCE_DIR}/native")
add_test(NAME link_vr_math_input COMMAND link_vr_tests)
set_tests_properties(link_vr_math_input PROPERTIES TIMEOUT 30)
add_executable(link_tests native/tests/main.cpp native/tests/parser_tests.cpp native/tests/script_tests.cpp native/tests/runtime_tests.cpp native/tests/exhibition_tests.cpp native/tests/afterlight_tests.cpp native/tests/walk_tests.cpp native/tests/guide_tests.cpp native/tests/network_tests.cpp native/tests/particle_tests.cpp native/tests/script_particle_tests.cpp native/tests/particle_runtime_tests.cpp)
target_link_libraries(link_tests PRIVATE link_core)
target_compile_definitions(link_tests PRIVATE LINK_SOURCE_DIR="${CMAKE_SOURCE_DIR}/native")
add_test(NAME link_core_tests COMMAND link_tests)
if(LINK_ASAN)
  # The core suite includes repeated interpreted particle updates under heap instrumentation.
  set_tests_properties(link_core_tests PROPERTIES TIMEOUT 60)
else()
  set_tests_properties(link_core_tests PROPERTIES TIMEOUT 30)
endif()
add_executable(link_remote_loader_tests native/tests/remote_loader_tests.cpp)
target_link_libraries(link_remote_loader_tests PRIVATE link_core)
add_test(NAME link_remote_loader_tests COMMAND link_remote_loader_tests)
set_tests_properties(link_remote_loader_tests PROPERTIES TIMEOUT 30)

if(WIN32)
  add_executable(link_protocol_probe native/tests/link_probe.cpp)
  target_link_libraries(link_protocol_probe PRIVATE link_core)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(LINK_OPENXR)
    add_library(link_xr_test_runtime SHARED native/tests/xr_test_runtime.cpp)
    target_include_directories(link_xr_test_runtime PRIVATE third_party/openxr-sdk/include)
    target_compile_definitions(link_xr_test_runtime PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(link_xr_test_runtime PRIVATE opengl32 user32)
    if(MSVC)
      target_compile_options(link_xr_test_runtime PRIVATE /W4 /utf-8 /permissive- /EHsc)
    endif()
  endif()
  if(Python3_Interpreter_FOUND)
    if(EXISTS "${CMAKE_SOURCE_DIR}/../link-server/link_server.py")
      add_test(NAME link_resource_cache_transport COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/native/tests/resource_cache_integration.py"
        --probe "$<TARGET_FILE:link_resource_cache_probe>"
        --server "${CMAKE_SOURCE_DIR}/../link-server/link_server.py")
      set_tests_properties(link_resource_cache_transport PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE)
    endif()
    add_test(NAME link_mouse_look COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/native/tests/mouse_look_integration.py"
      --executable "$<TARGET_FILE:LINK>" --worlds "${CMAKE_SOURCE_DIR}/native/worlds"
      --output "${CMAKE_BINARY_DIR}/mouse-look-qa")
    set_tests_properties(link_mouse_look PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    if(EXISTS "${CMAKE_SOURCE_DIR}/../link-game/server/asterfall.py")
      add_test(NAME link_magic_world COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/native/tests/magic_world_integration.py"
        --probe "$<TARGET_FILE:link_magic_world_probe>"
        --server "${CMAKE_SOURCE_DIR}/../link-game/server/asterfall.py"
        --worlds "${CMAKE_SOURCE_DIR}/../link-game/worlds"
        --output "${CMAKE_BINARY_DIR}/magic-world-qa/report.json")
      set_tests_properties(link_magic_world PROPERTIES TIMEOUT 60)
      if(LINK_VOICE)
        add_test(NAME link_voice_media COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_SOURCE_DIR}/native/tests/voice_integration.py"
          --probe "$<TARGET_FILE:link_voice_probe>"
          --server "${CMAKE_SOURCE_DIR}/../link-game/server/asterfall.py"
          --worlds "${CMAKE_SOURCE_DIR}/../link-game/worlds"
          --output "${CMAKE_BINARY_DIR}/voice-qa/report.json")
        set_tests_properties(link_voice_media PROPERTIES TIMEOUT 65)
      endif()
    endif()
    add_test(NAME link_npc_travel_transport COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/native/tests/npc_travel_integration.py"
      --probe "$<TARGET_FILE:link_npc_travel_probe>")
    set_tests_properties(link_npc_travel_transport PROPERTIES TIMEOUT 60)
    add_test(NAME link_shared_transport COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/native/tests/shared_integration.py"
      --probe "$<TARGET_FILE:link_shared_probe>")
    set_tests_properties(link_shared_transport PROPERTIES TIMEOUT 60)
    add_test(NAME link_remote_transport COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/native/tests/network_integration.py"
      --probe "$<TARGET_FILE:link_protocol_probe>" --loader "$<TARGET_FILE:link_remote_loader_tests>"
      --worlds "${CMAKE_SOURCE_DIR}/native/worlds")
    set_tests_properties(link_remote_transport PROPERTIES TIMEOUT 90)
    if(LINK_OPENXR)
      add_test(NAME link_openxr_synthetic COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/native/tests/xr_runtime_integration.py"
        --executable "$<TARGET_FILE:LINK>" --runtime "$<TARGET_FILE:link_xr_test_runtime>"
        --output "${CMAKE_BINARY_DIR}/xr-synthetic-qa")
      set_tests_properties(link_openxr_synthetic PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
      add_test(NAME link_vehicle_openxr COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/native/tests/vehicle_vr_integration.py"
        --executable "$<TARGET_FILE:LINK>" --runtime "$<TARGET_FILE:link_xr_test_runtime>"
        --output "${CMAKE_BINARY_DIR}/vehicle-xr-qa")
      set_tests_properties(link_vehicle_openxr PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
      add_test(NAME link_vr_browser_openxr COMMAND "${Python3_EXECUTABLE}"
        "${CMAKE_SOURCE_DIR}/native/tests/vr_browser_integration.py"
        --executable "$<TARGET_FILE:LINK>" --runtime "$<TARGET_FILE:link_xr_test_runtime>"
        --layout-probe "$<TARGET_FILE:link_vr_browser_tests>" --output "${CMAKE_BINARY_DIR}/vr-browser-qa")
      set_tests_properties(link_vr_browser_openxr PROPERTIES TIMEOUT 60 RUN_SERIAL TRUE)
    endif()
  endif()
endif()

if(WIN32)
  add_executable(link_model_renderer_tests native/tests/model_renderer_tests.cpp native/src/model_renderer.cpp native/src/connection_renderer.cpp)
  target_link_libraries(link_model_renderer_tests PRIVATE link_core opengl32 gdi32 user32 windowscodecs ole32)
  target_compile_definitions(link_model_renderer_tests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
  add_test(NAME link_model_graphics_state COMMAND link_model_renderer_tests)
  set_tests_properties(link_model_graphics_state PROPERTIES TIMEOUT 30 RUN_SERIAL TRUE)
  add_executable(link_image_tests native/tests/image_tests.cpp native/src/textures.cpp)
  target_link_libraries(link_image_tests PRIVATE link_core opengl32 gdi32 user32 windowscodecs ole32)
  target_compile_definitions(link_image_tests PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN LINK_SOURCE_DIR="${CMAKE_SOURCE_DIR}/native")
  add_test(NAME link_native_images COMMAND link_image_tests)
  set_tests_properties(link_native_images PROPERTIES TIMEOUT 30)
  add_test(NAME link_junction_confinement COMMAND powershell.exe -NoProfile -ExecutionPolicy Bypass
    -File "${CMAKE_SOURCE_DIR}/native/tests/junction-test.ps1"
    -Executable "$<TARGET_FILE:link_tests>" -BuildDirectory "${CMAKE_BINARY_DIR}")
  set_tests_properties(link_junction_confinement PROPERTIES TIMEOUT 30)
endif()

if(UNIX AND NOT APPLE)
  add_executable(link_posix_remote_probe native/tests/posix_remote_probe.cpp)
  target_link_libraries(link_posix_remote_probe PRIVATE link_core)
  find_package(Python3 COMPONENTS Interpreter QUIET)
  if(Python3_Interpreter_FOUND)
    add_test(NAME link_posix_document_transport COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/native/tests/network_integration.py"
      --probe "$<TARGET_FILE:link_posix_remote_probe>" --loader "$<TARGET_FILE:link_remote_loader_tests>"
      --worlds "${CMAKE_SOURCE_DIR}/native/worlds")
    set_tests_properties(link_posix_document_transport PROPERTIES TIMEOUT 90 ENVIRONMENT "LINK_POSIX_TEST_INTERRUPTS=1")
    add_test(NAME link_posix_shared_transport COMMAND "${Python3_EXECUTABLE}"
      "${CMAKE_SOURCE_DIR}/native/tests/shared_integration.py" --probe "$<TARGET_FILE:link_shared_probe>")
    set_tests_properties(link_posix_shared_transport PROPERTIES TIMEOUT 60)
  endif()
endif()
