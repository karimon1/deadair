cmake_minimum_required(VERSION 3.20)
project(SlopArena VERSION 1.3.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "" FORCE)
endif()

option(DEADAIR_BUILD_CLIENT "Build the graphical client (needs SDL3, OpenGL, OpenAL)" ON)
option(DEADAIR_BUILD_TESTS "Build automated tests" ON)

find_package(Threads REQUIRED)

# ------------------------------------------------------------------ vendored ENet (MIT)
set(ENET_SOURCES
  third_party/enet/callbacks.c third_party/enet/compress.c third_party/enet/host.c
  third_party/enet/list.c third_party/enet/packet.c third_party/enet/peer.c
  third_party/enet/protocol.c)
if(WIN32)
  add_library(enet STATIC ${ENET_SOURCES} third_party/enet/win32.c)
  target_link_libraries(enet PUBLIC ws2_32 winmm)
else()
  add_library(enet STATIC ${ENET_SOURCES} third_party/enet/unix.c)
  target_compile_definitions(enet PRIVATE HAS_SOCKLEN_T=1 HAS_FCNTL=1 HAS_POLL=1 HAS_MSGHDR_FLAGS=1
    HAS_GETADDRINFO=1 HAS_GETNAMEINFO=1 HAS_INET_PTON=1 HAS_INET_NTOP=1)
endif()
target_include_directories(enet PUBLIC third_party/enet/include)
set_target_properties(enet PROPERTIES POSITION_INDEPENDENT_CODE ON C_STANDARD 99)
target_compile_options(enet PRIVATE -w)

set(DA_WARNINGS -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
if(MINGW)
  # fewer DLLs to ship next to the .exe files
  add_link_options(-static-libgcc -static-libstdc++)
endif()

# ------------------------------------------------------------------ shared game logic
# Everything the dedicated server needs: no SDL, no OpenGL, no audio.
add_library(deadair_shared STATIC
  src/core/log.cpp src/core/fs.cpp src/core/config.cpp
  src/physics/collision.cpp src/physics/pmove.cpp
  src/gameplay/map.cpp src/gameplay/game_world.cpp src/gameplay/hitbox.cpp
  src/networking/protocol.cpp src/networking/net_common.cpp src/networking/discovery.cpp
  src/bots/navgraph.cpp src/bots/bot.cpp
  src/server/server.cpp
  src/client/client_session.cpp
  src/assets/mesh_builder.cpp src/assets/player_rig.cpp src/assets/prop_models.cpp
  src/utilities/png_write.cpp src/utilities/process.cpp)
target_include_directories(deadair_shared PUBLIC src include)
target_link_libraries(deadair_shared PUBLIC enet Threads::Threads)
target_compile_options(deadair_shared PRIVATE ${DA_WARNINGS})

# ------------------------------------------------------------------ dedicated server
add_executable(deadair_server src/server/server_main.cpp)
target_link_libraries(deadair_server PRIVATE deadair_shared)
target_compile_options(deadair_server PRIVATE ${DA_WARNINGS})

# ------------------------------------------------------------------ headless test client
add_executable(deadair_headless tools/headless_client.cpp)
target_link_libraries(deadair_headless PRIVATE deadair_shared)
target_compile_options(deadair_headless PRIVATE ${DA_WARNINGS})

# ------------------------------------------------------------------ asset generator
add_executable(deadair_assetgen tools/assetgen.cpp)
target_link_libraries(deadair_assetgen PRIVATE deadair_shared)
target_compile_options(deadair_assetgen PRIVATE ${DA_WARNINGS})

# ------------------------------------------------------------------ graphical client
if(DEADAIR_BUILD_CLIENT)
  find_package(SDL3 REQUIRED CONFIG)
  find_package(OpenGL REQUIRED)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(OPENAL REQUIRED IMPORTED_TARGET openal)

  add_executable(deadair
    src/client/main.cpp src/client/game_app.cpp src/client/game_view.cpp src/client/server_browser.cpp
    src/renderer/gl.cpp src/renderer/shader.cpp src/renderer/texture.cpp src/renderer/mesh.cpp
    src/renderer/framebuffer.cpp src/renderer/world_renderer.cpp src/renderer/postfx.cpp
    src/renderer/particles.cpp src/renderer/models.cpp src/renderer/renderer.cpp
    src/ui/font.cpp src/ui/ui_draw.cpp src/ui/menu.cpp src/ui/hud.cpp
    src/audio/audio.cpp src/audio/synth.cpp
    src/assets/stb_impl.cpp)
  target_include_directories(deadair PRIVATE src third_party/stb third_party/khronos)
  target_link_libraries(deadair PRIVATE deadair_shared SDL3::SDL3 OpenGL::GL PkgConfig::OPENAL)
  if(WIN32)
    set_target_properties(deadair PROPERTIES WIN32_EXECUTABLE ON)  # no console window
  endif()
  target_compile_options(deadair PRIVATE ${DA_WARNINGS})
endif()

# ------------------------------------------------------------------ tests
if(DEADAIR_BUILD_TESTS)
  enable_testing()
  add_executable(deadair_tests tests/test_main.cpp tests/test_physics.cpp tests/test_protocol.cpp
    tests/test_gameplay.cpp tests/test_weapons.cpp tests/test_network.cpp)
  target_link_libraries(deadair_tests PRIVATE deadair_shared)
  target_compile_options(deadair_tests PRIVATE ${DA_WARNINGS})
  add_test(NAME unit_and_integration COMMAND deadair_tests WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  set_tests_properties(unit_and_integration PROPERTIES ENVIRONMENT "DEADAIR_DATA=${CMAKE_SOURCE_DIR}")
  find_program(GLSLANG glslangValidator)
  if(GLSLANG)
    add_test(NAME shader_validation COMMAND ${CMAKE_SOURCE_DIR}/tests/validate_shaders.sh ${GLSLANG}
             WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  endif()
  add_test(NAME multiprocess_multiplayer COMMAND ${CMAKE_SOURCE_DIR}/tests/multiplayer_test.sh
           $<TARGET_FILE:deadair_server> $<TARGET_FILE:deadair_headless>
           WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
  set_tests_properties(multiprocess_multiplayer PROPERTIES TIMEOUT 120)
endif()

# ------------------------------------------------------------------ install
include(GNUInstallDirs)
install(TARGETS deadair_server RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(DEADAIR_BUILD_CLIENT)
  install(TARGETS deadair RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
  if(UNIX)
    # the player-facing command; the binary keeps its original name
    install(CODE "execute_process(COMMAND \"\${CMAKE_COMMAND}\" -E create_symlink deadair
      \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${CMAKE_INSTALL_BINDIR}/sloparena\")")
  endif()
  install(FILES packaging/sloparena.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES packaging/deadair.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/64x64/apps RENAME sloparena.png OPTIONAL)
endif()
install(DIRECTORY shaders maps assets config DESTINATION ${CMAKE_INSTALL_DATADIR}/deadair)
