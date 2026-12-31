cmake_minimum_required(VERSION 3.24)
project(portable_mods_sandbox LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif()

include(FetchContent)
include(CTest)

get_filename_component(REPO_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)
set(MODS_DIR "${REPO_ROOT}/mods")
set(LIBFPV_DIR "${MODS_DIR}/fpv-drone/vendor/libfpv")
set(SDL3_SRC_DIR "${LIBFPV_DIR}/third_party/SDL" CACHE PATH "Path to SDL3 source tree")
set(IMGUI_SRC_DIR "${LIBFPV_DIR}/third_party/imgui" CACHE PATH "Path to Dear ImGui source tree")

if(EMSCRIPTEN)
  set(_sb_default_with_fpv OFF)
else()
  set(_sb_default_with_fpv ON)
endif()
option(SANDBOX_WITH_FPV "Build with libfpv FPV drone simulator" ${_sb_default_with_fpv})
# OFF leaves Pogo Action out of the program: mode, menu, links, model and sounds. The main site is built that way.
option(SANDBOX_WITH_POGO "Include the Pogo Action mode" ON)

if(SANDBOX_WITH_FPV AND NOT EXISTS "${LIBFPV_DIR}/CMakeLists.txt")
  message(FATAL_ERROR "libfpv submodule not initialized. Run: git submodule update --init && git -C mods/fpv-drone/vendor/libfpv submodule update --init")
endif()
if(NOT EXISTS "${SDL3_SRC_DIR}/CMakeLists.txt" OR NOT EXISTS "${IMGUI_SRC_DIR}/imgui.cpp")
  message(FATAL_ERROR "SDL3/ImGui submodules not initialized. Run: git submodule update --init && git -C mods/fpv-drone/vendor/libfpv submodule update --init third_party/SDL third_party/imgui")
endif()

# ---------------------------------------------------------------------------
# 1. Single SDL3 build (shared on Android for SDLActivity JNI; static on desktop/web)
# ---------------------------------------------------------------------------
if(ANDROID)
  set(SDL_SHARED ON CACHE BOOL "" FORCE)
  set(SDL_STATIC OFF CACHE BOOL "" FORCE)
  set(SDL_OPENGLES ON CACHE BOOL "" FORCE)
  set(SANDBOX_SDL_TARGET SDL3::SDL3)
else()
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  if(EMSCRIPTEN)
    set(SDL_OPENGLES ON CACHE BOOL "" FORCE)
    set(SDL_PTHREADS OFF CACHE BOOL "" FORCE)
  endif()
  set(SANDBOX_SDL_TARGET SDL3::SDL3-static)
endif()
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)
set(SDL_CAMERA OFF CACHE BOOL "" FORCE)
set(SDL_DIALOG OFF CACHE BOOL "" FORCE)
set(SDL_TRAY OFF CACHE BOOL "" FORCE)
set(SDL_POWER OFF CACHE BOOL "" FORCE)
set(SDL_HAPTIC OFF CACHE BOOL "" FORCE)
set(SDL_GPU OFF CACHE BOOL "" FORCE)
set(SDL_JOYSTICK ON CACHE BOOL "" FORCE)
set(SDL_SENSOR ON CACHE BOOL "" FORCE)
add_subdirectory("${SDL3_SRC_DIR}" "${CMAKE_BINARY_DIR}/deps/sdl3" EXCLUDE_FROM_ALL)

# ---------------------------------------------------------------------------
# 2. libfpv (direct from ../mods/fpv-drone/vendor/libfpv, no duplicate SDL3)
#    Omitted cleanly when SANDBOX_WITH_FPV=OFF (default on Emscripten/web).
# ---------------------------------------------------------------------------
if(SANDBOX_WITH_FPV)
  set(LIBFPV_WITH_SDL OFF CACHE BOOL "" FORCE)
  set(LIBFPV_WITH_OVERLAY ON CACHE BOOL "" FORCE)
  set(LIBFPV_BUILD_TESTS OFF CACHE BOOL "" FORCE)
  set(LIBFPV_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
  if(ANDROID)
    # Ensure libwebsockets builds cleanly under Android NDK without desktop-only features
    set(LWS_WITH_SYS_ASYNC_DNS OFF CACHE BOOL "" FORCE)
    set(LWS_WITHOUT_DAEMONIZE ON CACHE BOOL "" FORCE)
    set(LWS_IPV6 OFF CACHE BOOL "" FORCE)
  endif()
  add_subdirectory("${LIBFPV_DIR}" "${CMAKE_BINARY_DIR}/deps/libfpv" EXCLUDE_FROM_ALL)

  if(ANDROID)
    # Android packages and loads unversioned libfpv.so with SONAME libfpv.so (never NO_SONAME,
    # which embeds a build path in DT_NEEDED). Betaflight PG sections need an lld-compatible ELF script.
    set(_libfpv_sitl_ld "${CMAKE_CURRENT_SOURCE_DIR}/android/sitl_android.ld")
    set_target_properties(fpv PROPERTIES
      VERSION ""
      SOVERSION ""
    )
    target_link_options(fpv PRIVATE
      "-T${_libfpv_sitl_ld}"
      "-Wl,--version-script=${LIBFPV_DIR}/cmake/libfpv.map"
      "-Wl,--exclude-libs,ALL"
      "-Wl,-z,nodelete"
      "-Wl,-Bsymbolic"
    )
    target_link_libraries(fpv PRIVATE dl m log)
  endif()
endif()

# ---------------------------------------------------------------------------
# 3. Jolt Physics (FetchContent)
# ---------------------------------------------------------------------------
set(TARGET_UNIT_TESTS OFF CACHE BOOL "" FORCE)
set(TARGET_HELLO_WORLD OFF CACHE BOOL "" FORCE)
set(TARGET_PERFORMANCE_TEST OFF CACHE BOOL "" FORCE)
set(TARGET_SAMPLES OFF CACHE BOOL "" FORCE)
set(TARGET_VIEWER OFF CACHE BOOL "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(INTERPROCEDURAL_OPTIMIZATION OFF CACHE BOOL "" FORCE)
set(ENABLE_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(DEBUG_RENDERER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(PROFILER_IN_DEBUG_AND_RELEASE OFF CACHE BOOL "" FORCE)
set(DOUBLE_PRECISION OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MSVC_RUNTIME_LIBRARY OFF CACHE BOOL "" FORCE)
if(ANDROID OR EMSCRIPTEN)
  # Disable x86 SIMD toggles when cross-compiling for ARM64/ARMv7 or WebAssembly
  set(USE_SSE4_1 OFF CACHE BOOL "" FORCE)
  set(USE_SSE4_2 OFF CACHE BOOL "" FORCE)
  set(USE_AVX OFF CACHE BOOL "" FORCE)
  set(USE_AVX2 OFF CACHE BOOL "" FORCE)
  set(USE_AVX512 OFF CACHE BOOL "" FORCE)
  set(USE_F16C OFF CACHE BOOL "" FORCE)
  set(USE_FMADD OFF CACHE BOOL "" FORCE)
  set(USE_LZCNT OFF CACHE BOOL "" FORCE)
  set(USE_TZCNT OFF CACHE BOOL "" FORCE)
  set(OVERRIDE_CXX_FLAGS OFF CACHE BOOL "" FORCE)
endif()
if(EMSCRIPTEN)
  # Single-threaded WASM (no pthreads / SharedArrayBuffer / COOP-COEP needed on GitHub Pages)
  set(USE_WASM_SIMD OFF CACHE BOOL "" FORCE)
  set(CPP_EXCEPTIONS_ENABLED OFF CACHE BOOL "" FORCE)
  set(CPP_RTTI_ENABLED OFF CACHE BOOL "" FORCE)
endif()

FetchContent_Declare(
  JoltPhysics
  GIT_REPOSITORY https://github.com/jrouwe/JoltPhysics.git
  GIT_TAG v5.2.0
  GIT_SHALLOW TRUE
  SOURCE_SUBDIR Build
)
FetchContent_MakeAvailable(JoltPhysics)
if(EMSCRIPTEN)
  # Jolt v5.2.0 Core.h references std::is_trivial without explicitly including <type_traits>,
  # which LLVM/libc++ 23 (Emscripten 7+) no longer pulls in transitively.
  target_compile_options(Jolt PUBLIC "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include type_traits>")
endif()

# ---------------------------------------------------------------------------
# 4. Dear ImGui (from libfpv's third_party/imgui + SDL3 & OpenGL3/GLES3 backends)
# ---------------------------------------------------------------------------
add_library(sandbox_imgui STATIC
  "${IMGUI_SRC_DIR}/imgui.cpp"
  "${IMGUI_SRC_DIR}/imgui_draw.cpp"
  "${IMGUI_SRC_DIR}/imgui_tables.cpp"
  "${IMGUI_SRC_DIR}/imgui_widgets.cpp"
  "${IMGUI_SRC_DIR}/backends/imgui_impl_sdl3.cpp"
  "${IMGUI_SRC_DIR}/backends/imgui_impl_opengl3.cpp"
)
target_include_directories(sandbox_imgui PUBLIC
  "${IMGUI_SRC_DIR}"
  "${IMGUI_SRC_DIR}/backends"
)
target_link_libraries(sandbox_imgui PUBLIC ${SANDBOX_SDL_TARGET})
if(ANDROID)
  target_compile_definitions(sandbox_imgui PUBLIC IMGUI_IMPL_OPENGL_ES3)
  target_link_libraries(sandbox_imgui PUBLIC GLESv3)
elseif(EMSCRIPTEN)
  target_compile_definitions(sandbox_imgui PUBLIC IMGUI_IMPL_OPENGL_ES3)
elseif(WIN32)
  target_link_libraries(sandbox_imgui PUBLIC opengl32)
endif()

# ---------------------------------------------------------------------------
# 5. Direct-linked pure-C11 mod cores (zero copied code)
# ---------------------------------------------------------------------------
add_library(portable_mod_cores STATIC
  "${MODS_DIR}/quake-movement/core/qm_physics.c"
  "${MODS_DIR}/quake-movement/core/qm_tune.c"
  "${MODS_DIR}/quake-movement/core/qm_stim.c"
  "${MODS_DIR}/grapple/core/grapple_physics.c"
  "${MODS_DIR}/weighty-aim/core/weighty_aim.c"
  "${MODS_DIR}/free-aim/core/free_aim.c"
  "${MODS_DIR}/touch-controls/core/touch_controls.c"
  "${MODS_DIR}/touch-controls/core/tc_look_accel.c"
  "${MODS_DIR}/trackpad-aim/core/trackpad_aim.c"
  "${MODS_DIR}/aim-analytics/core/aim_analytics.c"
  $<$<BOOL:${SANDBOX_WITH_POGO}>:${MODS_DIR}/pogo-action/core/pogo_action.c>
  "${MODS_DIR}/parkour-gen/core/parkour_gen.c"
  "${MODS_DIR}/wall-ride/core/wall_ride.c"
  "${MODS_DIR}/pilot-guns/core/pilot_guns.c"
  "${MODS_DIR}/pilot-guns/core/pilot_guns_data.c"
  "${MODS_DIR}/pilot-guns/core/pg_tune.c"
  "${MODS_DIR}/pilot-guns/core/smart_lock.c"
  "${MODS_DIR}/projectiles/core/projectile.c"
  "${MODS_DIR}/projectiles/core/blast.c"
  "${MODS_DIR}/projectiles/core/thrown.c"
  "${MODS_DIR}/grenades/core/grenades.c"
  "${MODS_DIR}/grenades/core/gn_tune.c"
  "${MODS_DIR}/aim-assist/core/aim_assist.c"
  "${MODS_DIR}/aim-assist/core/look_stick.c"
  "${MODS_DIR}/rope-swing/core/rope_line.c"
  "${MODS_DIR}/rope-swing/core/rope_swing.c"
  "${MODS_DIR}/rope-swing/core/rope_motion.c"
  "${MODS_DIR}/rope-swing/anim/rope_anim.c"
  "${MODS_DIR}/maneuver-gear/core/maneuver_gear.c"
  "${MODS_DIR}/maneuver-gear/core/gear_moves.c"
  "${MODS_DIR}/maneuver-gear/anim/gear_anim.c"
  "${MODS_DIR}/maneuver-gear/anim/gear_tricks.c"
  "${MODS_DIR}/maneuver-gear/score/gear_flow.c"
  "${MODS_DIR}/maneuver-gear/training/gear_strike.c"
  "${MODS_DIR}/maneuver-gear/training/gear_cart.c"
  "${MODS_DIR}/maneuver-gear/training/gear_walker.c"
  "${MODS_DIR}/maneuver-gear/training/gear_release.c"
  "${MODS_DIR}/swing-poses/core/swing_poses.c"
  "${MODS_DIR}/swing-poses/core/sp_clips_data.c"
  "${MODS_DIR}/swing-poses/courier/courier.c"
)
target_include_directories(portable_mod_cores PUBLIC
  "${MODS_DIR}/quake-movement/core"
  "${MODS_DIR}/grapple/core"
  "${MODS_DIR}/weighty-aim/core"
  "${MODS_DIR}/free-aim/core"
  "${MODS_DIR}/touch-controls/core"
  "${MODS_DIR}/trackpad-aim/core"
  "${MODS_DIR}/zoom-sens/core"
  "${MODS_DIR}/aim-analytics/core"
  "${MODS_DIR}/pogo-action/core"
  "${MODS_DIR}/parkour-gen/core"
  "${MODS_DIR}/wall-ride/core"
  "${MODS_DIR}/pilot-guns/core"
  "${MODS_DIR}/projectiles/core"
  "${MODS_DIR}/grenades/core"
  "${MODS_DIR}/aim-assist/core"
  "${MODS_DIR}/rope-swing/core"
  "${MODS_DIR}/rope-swing/anim"
  "${MODS_DIR}/maneuver-gear/core"
  "${MODS_DIR}/maneuver-gear/anim"
  "${MODS_DIR}/maneuver-gear/score"
  "${MODS_DIR}/maneuver-gear/training"
)
if(NOT MSVC)
  target_compile_options(portable_mod_cores PRIVATE -Wall -Wextra)
endif()

# ---------------------------------------------------------------------------
# 6. Headless simulation core (Gym + Jolt Physics + Touch Adapter + Mods)
# ---------------------------------------------------------------------------
# Hornet V4 player model, embedded in the binary (the web deploy ships only index.{html,js,wasm})
set(_sb_hornet_glb "${CMAKE_CURRENT_SOURCE_DIR}/assets/hornet/Hornet-V4.glb")
add_custom_command(
  OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/hornet_glb.c"
  COMMAND ${CMAKE_COMMAND} -DIN=${_sb_hornet_glb} -DOUT=${CMAKE_CURRENT_BINARY_DIR}/hornet_glb.c -DNAME=sb_hornet_glb
          -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_binary.cmake"
  DEPENDS "${_sb_hornet_glb}" "${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed_binary.cmake"
  VERBATIM)
# Web Swing runs the supplied script. Pin the compiler and VM to the same Luau revision.
set(LUAU_BUILD_CLI OFF CACHE BOOL "" FORCE)
set(LUAU_BUILD_TESTS OFF CACHE BOOL "" FORCE)
FetchContent_Declare(luau
  URL https://codeload.github.com/luau-lang/luau/tar.gz/e190754565fd9aae95d81007902fe184193b0689
  URL_HASH SHA256=f21288333abf5e82993b252508bbd1efe9be305482995c54115644976f3463c1
  SOURCE_SUBDIR skip_automatic_add)
FetchContent_MakeAvailable(luau)
add_subdirectory("${luau_SOURCE_DIR}" "${luau_BINARY_DIR}" EXCLUDE_FROM_ALL)
target_compile_definitions(Luau.VM PUBLIC LUA_USE_LONGJMP=1)
if(EMSCRIPTEN)
  target_compile_options(Luau.Compiler PRIVATE -fexceptions -include stdlib.h)
  target_compile_options(Luau.Ast PRIVATE -fexceptions -include stdlib.h)
  target_link_options(Luau.Compiler INTERFACE -fexceptions)
endif()
set(WEB_MOD "${MODS_DIR}/web-swing-inbox")
set(WEB_SCRIPT "")
foreach(part host web_swing connect)
  set(path "${WEB_MOD}/source/${part}.luau")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${path}")
  file(READ "${path}" contents)
  string(APPEND WEB_SCRIPT "${contents}\n")
endforeach()
string(HEX "${WEB_SCRIPT}" WEB_HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," WEB_BYTES "${WEB_HEX}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${WEB_MOD}/NOTICE.txt" "${WEB_MOD}/LICENSE")
file(READ "${WEB_MOD}/NOTICE.txt" WEB_NOTICE)
file(READ "${WEB_MOD}/LICENSE" WEB_LICENSE)
file(READ "${luau_SOURCE_DIR}/LICENSE.txt" LUAU_NOTICE)
file(READ "${luau_SOURCE_DIR}/lua_LICENSE.txt" LUA_NOTICE)
configure_file("${WEB_MOD}/source/web_script.inc.in" generated/web_script.inc @ONLY)
set(SANDBOX_POGO_SOURCES "")
if(SANDBOX_WITH_POGO)
  set(SANDBOX_POGO_SOURCES src/pogo_mode.cpp src/player_model.c src/player_rig.cpp "${CMAKE_CURRENT_BINARY_DIR}/hornet_glb.c")
endif()
add_library(sandbox_sim STATIC
  src/web_mode.cpp
  src/web_character.cpp
  src/gym_map.cpp
  src/movement_audio.cpp
  src/range_dummy.cpp
  src/armour_target.cpp
  src/range_discs.cpp
  src/aim_drills.cpp
  src/advanced_trainer.cpp
  src/duel_arena.cpp
  src/weapons.cpp
  src/physics_world.cpp
  src/apex_traversal.cpp
  src/apex_course.cpp
  src/parkour_mode.cpp
  src/movement_lesson.cpp
  src/lesson_titanfall.cpp
  src/lesson_apex.cpp
  src/rope_body.cpp
  src/rope_fx.cpp
  src/rope_mode.cpp
  src/wall_ride_mode.cpp
  src/gear_mode.cpp
  src/gear_fx.cpp
  src/gear_dummies.cpp
  src/gear_traffic.cpp
  src/weapon_audio.cpp
  src/sandbox_settings.cpp
  src/tuning.cpp
  src/touch_input_adapter.cpp
  src/brush_stroke.c
  src/web_pad_layout.c
  src/ascii_glyphs.c
  ${SANDBOX_POGO_SOURCES}
)
target_include_directories(sandbox_sim PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_compile_definitions(sandbox_sim PUBLIC
  SB_WITH_FPV=$<IF:$<BOOL:${SANDBOX_WITH_FPV}>,1,0>
  SB_WITH_POGO=$<IF:$<BOOL:${SANDBOX_WITH_POGO}>,1,0>
)
target_include_directories(sandbox_sim PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(sandbox_sim PUBLIC
  Luau.VM Luau.Compiler
  portable_mod_cores
  Jolt
)
if(NOT MSVC)
  target_compile_options(sandbox_sim PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ---------------------------------------------------------------------------
# 7. Main Testing Sandbox Binary (libmain.so on Android; index.html on web; exe on desktop)
# ---------------------------------------------------------------------------
set(SANDBOX_APP_SOURCES
  src/main.cpp
  src/imgui_touch.cpp
  src/input_manager.cpp
  src/renderer.cpp
  src/sandbox_app.cpp
  src/parkour_app.cpp
  src/parkour_view.cpp
  src/parkour_ui.cpp
  src/lesson_app.cpp
  src/lesson_ui.cpp
  src/sandbox_bolts.cpp
  src/sandbox_blasts.cpp
  src/sandbox_grapple.cpp
  src/sandbox_nades.cpp
  src/ui_hud.cpp
  src/titanfall_ui.cpp
  src/trainer_ui.cpp
)
if(SANDBOX_WITH_FPV)
  list(APPEND SANDBOX_APP_SOURCES src/fpv_bridge.cpp)
endif()

if(ANDROID)
  add_library(main SHARED ${SANDBOX_APP_SOURCES})
  set(SANDBOX_APP_TARGET main)
  target_compile_definitions(${SANDBOX_APP_TARGET} PRIVATE SB_USE_GLES3=1)
else()
  add_executable(portable_mods_sandbox ${SANDBOX_APP_SOURCES})
  set(SANDBOX_APP_TARGET portable_mods_sandbox)
  if(EMSCRIPTEN)
    target_compile_definitions(${SANDBOX_APP_TARGET} PRIVATE SB_USE_GLES3=1)
    set_target_properties(${SANDBOX_APP_TARGET} PROPERTIES
      OUTPUT_NAME "index"
      SUFFIX ".html"
    )
  endif()
endif()

target_include_directories(${SANDBOX_APP_TARGET} PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
  "${MODS_DIR}/touch-controls/core"
)
if(SANDBOX_WITH_FPV)
  target_include_directories(${SANDBOX_APP_TARGET} PRIVATE "${LIBFPV_DIR}/docs/renderers")
endif()

target_link_libraries(${SANDBOX_APP_TARGET} PRIVATE
  sandbox_sim
  sandbox_imgui
  ${SANDBOX_SDL_TARGET}
)
if(SANDBOX_WITH_FPV)
  target_link_libraries(${SANDBOX_APP_TARGET} PRIVATE libfpv::fpv)
endif()

if(ANDROID)
  target_link_libraries(${SANDBOX_APP_TARGET} PRIVATE GLESv3 EGL android log)
elseif(EMSCRIPTEN)
  set(_sb_web_shell "${CMAKE_CURRENT_SOURCE_DIR}/web/shell.html")
  if(NOT SANDBOX_WITH_POGO) # The page's text and links come without it too
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_sb_web_shell}")
    file(READ "${_sb_web_shell}" _sb_page)
    string(REGEX REPLACE "<!--pogo-->[^\n]*<!--/pogo-->" "" _sb_page "${_sb_page}")
    string(REGEX REPLACE "[^\n]*//pogo\n" "" _sb_page "${_sb_page}")
    set(_sb_web_shell "${CMAKE_CURRENT_BINARY_DIR}/generated/shell.html")
    file(WRITE "${_sb_web_shell}" "${_sb_page}")
  endif()
  set(_sb_web_hid   "${CMAKE_CURRENT_SOURCE_DIR}/web/webhid_controller.js")
  set(_sb_exported_funcs "['_main','_sb_web_push_device_motion','_sb_web_push_webhid_imu','_sb_web_push_webhid_gamepad','_sb_web_push_webhid_touchpad','_sb_web_set_webhid_connected','_sb_web_on_user_gesture','_sb_web_set_canvas_size','_sb_web_set_safe_area','_sb_web_on_visibility_change','_sb_web_on_window_focus_change','_sb_web_debug_state','_sb_web_on_storage_ready','_sb_web_on_pointer_lock_change','_sb_web_reset_input','_sb_web_enable_touch_ui','_sb_web_toggle_menu','_sb_web_set_mouse_motion_scale','_sb_web_debug_set','_sb_web_controller_report','_sb_web_steam_desktop_hint','_sb_web_set_keyboard_layout']")
  target_link_options(${SANDBOX_APP_TARGET} PRIVATE
    "--shell-file" "${_sb_web_shell}"
    "-sUSE_WEBGL2=1"
    "-sFULL_ES3=1"
    "-sMIN_WEBGL_VERSION=2"
    "-sMAX_WEBGL_VERSION=2"
    "-sALLOW_MEMORY_GROWTH=1"
    "-sINITIAL_MEMORY=67108864"
    "-sSTACK_SIZE=2097152"
    "-sNO_EXIT_RUNTIME=1"
    "-sENVIRONMENT=web"
    "-sEXPORTED_FUNCTIONS=${_sb_exported_funcs}"
    "-sEXPORTED_RUNTIME_METHODS=['ccall','cwrap']"
    "-lidbfs.js"
  )
  set_property(TARGET ${SANDBOX_APP_TARGET} APPEND PROPERTY LINK_DEPENDS "${_sb_web_shell}")
  add_custom_command(TARGET ${SANDBOX_APP_TARGET} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_sb_web_hid}" "$<TARGET_FILE_DIR:${SANDBOX_APP_TARGET}>/webhid_controller.js"
    VERBATIM
  )
elseif(WIN32)
  target_link_libraries(${SANDBOX_APP_TARGET} PRIVATE opengl32)
  if(MINGW)
    target_link_options(${SANDBOX_APP_TARGET} PRIVATE -static-libgcc -static-libstdc++ -static)
  endif()
  set_target_properties(${SANDBOX_APP_TARGET} PROPERTIES WIN32_EXECUTABLE OFF)
  if(SANDBOX_WITH_FPV)
    add_custom_command(TARGET ${SANDBOX_APP_TARGET} POST_BUILD
      COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:fpv> $<TARGET_FILE_DIR:${SANDBOX_APP_TARGET}>
      VERBATIM
    )
  endif()
endif()
if(NOT MSVC)
  target_compile_options(${SANDBOX_APP_TARGET} PRIVATE -Wall -Wextra -Wno-unused-parameter)
endif()

# ---------------------------------------------------------------------------
# 8. Headless Automated Smoke Test Suite (CTest — desktop/host builds)
# ---------------------------------------------------------------------------
if(NOT ANDROID AND NOT EMSCRIPTEN AND SANDBOX_WITH_POGO) # the suites also play Pogo
  add_executable(pogo_tower_test tests/pogo_tower_test.cpp)
  target_link_libraries(pogo_tower_test PRIVATE sandbox_sim)
  if(MINGW)
    target_link_options(pogo_tower_test PRIVATE -static-libgcc -static-libstdc++ -static)
  endif()
  add_test(NAME pogo_tower COMMAND pogo_tower_test)
  add_executable(web_swing_test tests/web_swing_test.cpp)
  target_link_libraries(web_swing_test PRIVATE sandbox_sim)
  if(MINGW)
    target_link_options(web_swing_test PRIVATE -static-libgcc -static-libstdc++ -static)
  endif()
  add_test(NAME web_swing_test COMMAND web_swing_test)
  add_executable(movement_audio_test tests/movement_audio_test.cpp)
  target_link_libraries(movement_audio_test PRIVATE sandbox_sim)
  if(MINGW)
    target_link_options(movement_audio_test PRIVATE -static-libgcc -static-libstdc++ -static)
  endif()
  add_test(NAME movement_audio_test COMMAND movement_audio_test)
  add_executable(movement_feedback_test tests/movement_feedback_test.cpp)
  target_include_directories(movement_feedback_test PRIVATE src)
  target_link_libraries(movement_feedback_test PRIVATE portable_mod_cores)
  if(MINGW)
    target_link_options(movement_feedback_test PRIVATE -static-libgcc -static-libstdc++ -static)
  endif()
  add_test(NAME movement_feedback_test COMMAND movement_feedback_test)
  add_executable(sandbox_smoke_tests
    tests/smoke_tests.cpp
  )
  target_include_directories(sandbox_smoke_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${MODS_DIR}/touch-controls/core"
  )
  target_link_libraries(sandbox_smoke_tests PRIVATE
    sandbox_sim
  )
  if(SANDBOX_WITH_FPV)
    target_link_libraries(sandbox_smoke_tests PRIVATE libfpv::fpv)
  endif()
  if(WIN32)
    if(MINGW)
      target_link_options(sandbox_smoke_tests PRIVATE -static-libgcc -static-libstdc++ -static)
    endif()
    if(SANDBOX_WITH_FPV)
      add_custom_command(TARGET sandbox_smoke_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:fpv> $<TARGET_FILE_DIR:sandbox_smoke_tests>
        VERBATIM
      )
    endif()
  endif()
  if(NOT MSVC)
    target_compile_options(sandbox_smoke_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)
  endif()

  add_test(NAME sandbox_smoke_tests COMMAND sandbox_smoke_tests)

  # Headless SandboxApp integration suites (Apex Legends, Titanfall 2, Wall Ride, Rope Swing, Maneuver Gear and Maneuver Gear Classic, Parkour, Pilot Guns, Aim Assist, settings)
  foreach(MOVE_TEST grapple_target_test apex_movement_test pilot_movement_test crouch_toggle_test wall_ride_mode_test rope_mode_test gear_mode_test gear_classic_mode_test parkour_mode_test parkour_play_test web_mode_test pilot_guns_test heavy_guns_test explosives_test aim_assist_test tuning_test titanfall_ui_test stim_test movement_lesson_test)
    set(MOVE_TEST_SOURCES
      tests/${MOVE_TEST}.cpp
      src/sandbox_app.cpp
      src/sandbox_bolts.cpp
      src/sandbox_blasts.cpp
      src/sandbox_grapple.cpp
      src/sandbox_nades.cpp
      src/parkour_app.cpp
      src/parkour_view.cpp
      src/lesson_app.cpp
      src/input_manager.cpp
      src/renderer.cpp
    )
    if(SANDBOX_WITH_FPV)
      list(APPEND MOVE_TEST_SOURCES src/fpv_bridge.cpp)
    endif()
    if(MOVE_TEST STREQUAL "titanfall_ui_test")
      list(APPEND MOVE_TEST_SOURCES src/titanfall_ui.cpp src/imgui_touch.cpp)
    endif()
    if(MOVE_TEST STREQUAL "movement_lesson_test")
      list(APPEND MOVE_TEST_SOURCES src/lesson_ui.cpp src/parkour_ui.cpp src/titanfall_ui.cpp src/imgui_touch.cpp)
    endif()
    add_executable(${MOVE_TEST} ${MOVE_TEST_SOURCES})
    if(MOVE_TEST STREQUAL "titanfall_ui_test" OR MOVE_TEST STREQUAL "movement_lesson_test")
      target_link_libraries(${MOVE_TEST} PRIVATE sandbox_imgui)
    endif()
    target_include_directories(${MOVE_TEST} PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}/src"
      "${MODS_DIR}/touch-controls/core"
    )
    if(SANDBOX_WITH_FPV)
      target_include_directories(${MOVE_TEST} PRIVATE "${LIBFPV_DIR}/docs/renderers")
    endif()
    target_link_libraries(${MOVE_TEST} PRIVATE
      sandbox_sim
      ${SANDBOX_SDL_TARGET}
    )
    if(SANDBOX_WITH_FPV)
      target_link_libraries(${MOVE_TEST} PRIVATE libfpv::fpv)
    endif()
    if(WIN32)
      target_link_libraries(${MOVE_TEST} PRIVATE opengl32)
      if(MINGW)
        target_link_options(${MOVE_TEST} PRIVATE -static-libgcc -static-libstdc++ -static)
      endif()
      if(SANDBOX_WITH_FPV)
        add_custom_command(TARGET ${MOVE_TEST} POST_BUILD
          COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:fpv> $<TARGET_FILE_DIR:${MOVE_TEST}>
          VERBATIM
        )
      endif()
    endif()
    if(NOT MSVC)
      target_compile_options(${MOVE_TEST} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
    if(MOVE_TEST STREQUAL "gear_mode_test") # In parts, side by side
      foreach(GEAR_PART moves carts chase walkers)
        add_test(NAME ${MOVE_TEST}_${GEAR_PART} COMMAND ${MOVE_TEST} ${GEAR_PART})
      endforeach()
    elseif(MOVE_TEST STREQUAL "pilot_movement_test")
      foreach(PILOT_PART moves classic course edges slides)
        add_test(NAME ${MOVE_TEST}_${PILOT_PART} COMMAND ${MOVE_TEST} --${PILOT_PART})
      endforeach()
    elseif(MOVE_TEST STREQUAL "heavy_guns_test")
      foreach(HEAVY_PART flight walls rest)
        add_test(NAME ${MOVE_TEST}_${HEAVY_PART} COMMAND ${MOVE_TEST} ${HEAVY_PART})
      endforeach()
    elseif(MOVE_TEST STREQUAL "explosives_test")
      foreach(BLAST_PART launchers grenades walls unlimited keys target rest)
        add_test(NAME ${MOVE_TEST}_${BLAST_PART} COMMAND ${MOVE_TEST} ${BLAST_PART})
      endforeach()
    elseif(MOVE_TEST STREQUAL "tuning_test")
      foreach(TUNING_PART ends rest)
        add_test(NAME ${MOVE_TEST}_${TUNING_PART} COMMAND ${MOVE_TEST} ${TUNING_PART})
      endforeach()
    else()
      add_test(NAME ${MOVE_TEST} COMMAND ${MOVE_TEST})
    endif()
  endforeach()
  add_test(NAME apex_movement_test_game COMMAND apex_movement_test game)
  # The controller test walks the real menu
  target_sources(parkour_mode_test PRIVATE src/parkour_ui.cpp)
  target_link_libraries(parkour_mode_test PRIVATE sandbox_imgui)
endif()
