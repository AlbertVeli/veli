cmake_minimum_required(VERSION 3.22)
project(veli VERSION 0.1.0 LANGUAGES C)

include(GNUInstallDirs)
include(CTest)
option(USE_SYSTEM_BOX2D "Use installed Box2D 3.x instead of the submodule" OFF)

option(VELI_WERROR "Treat VELI compiler warnings as errors" ON)
option(VELI_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

if(VELI_SANITIZERS)
    if(MSVC OR NOT CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "VELI_SANITIZERS requires GCC or Clang")
    endif()
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(PkgConfig QUIET)
if(USE_SYSTEM_BOX2D)
    find_package(box2d 3...<4 CONFIG QUIET)
    if(NOT TARGET box2d::box2d AND PkgConfig_FOUND)
        pkg_check_modules(BOX2D QUIET IMPORTED_TARGET "box2d>=3" "box2d<4")
        if(BOX2D_FOUND)
            add_library(box2d::box2d ALIAS PkgConfig::BOX2D)
        endif()
    endif()
    if(NOT TARGET box2d::box2d)
        message(FATAL_ERROR "USE_SYSTEM_BOX2D requires installed Box2D 3.x development files. Install them or use -DUSE_SYSTEM_BOX2D=OFF.")
    endif()
else()
    if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/external/box2d/CMakeLists.txt")
        message(FATAL_ERROR "Missing Box2D. Run git submodule update --init --recursive")
    endif()
    set(BUILD_SHARED_LIBS OFF)
    set(BOX2D_PROFILE OFF)
    set(BOX2D_VALIDATE ON)
    add_subdirectory(external/box2d EXCLUDE_FROM_ALL)
endif()

# Unix packages commonly provide .pc files, while Windows toolchains
# often provide only CMake config packages.
if(PkgConfig_FOUND)
    pkg_check_modules(SDL2 QUIET IMPORTED_TARGET sdl2)
    pkg_check_modules(CJSON QUIET IMPORTED_TARGET libcjson>=1.7.13)
endif()
if(TARGET PkgConfig::SDL2)
    set(veli_sdl PkgConfig::SDL2)
else()
    find_package(SDL2 CONFIG REQUIRED)
    set(veli_sdl SDL2::SDL2)
endif()
if(TARGET PkgConfig::CJSON)
    set(veli_json PkgConfig::CJSON)
else()
    find_package(cJSON 1.7.13 CONFIG REQUIRED)
    if(TARGET cjson)
        set(veli_json cjson)
    else()
        set(veli_json cjson-static)
    endif()
endif()

# Simulation core: no SDL, so tests can run headless.
add_library(veli_core STATIC src/bike.c src/game.c src/params.c src/sim.c src/spline.c src/terrain.c src/tiled.c)
target_include_directories(veli_core PUBLIC src)
target_link_libraries(veli_core PUBLIC box2d::box2d PRIVATE ${veli_json})
if(NOT TARGET PkgConfig::CJSON)
    target_compile_definitions(veli_core PRIVATE VELI_CJSON_SUBDIR)
endif()
if(NOT MSVC)
    target_link_libraries(veli_core PUBLIC m)
endif()

add_executable(veli src/main.c)
target_link_libraries(veli PRIVATE veli_core ${veli_sdl})

# Read the source map directly during development and locate installed data
# relative to the executable so staged installs remain relocatable.
file(RELATIVE_PATH asset_dir "${CMAKE_INSTALL_FULL_BINDIR}" "${CMAKE_INSTALL_FULL_DATADIR}/veli/assets")
target_compile_definitions(veli PRIVATE
    VELI_BUILD_DIR="$<TARGET_FILE_DIR:veli>/"
    VELI_SOURCE_ASSETS="${CMAKE_CURRENT_SOURCE_DIR}/assets"
    VELI_DEFAULT_ASSETS="${CMAKE_INSTALL_FULL_DATADIR}/veli/assets"
    VELI_INSTALLED_ASSETS="${asset_dir}")

function(veli_target_defaults target)
    set_target_properties(${target} PROPERTIES C_STANDARD 17 C_STANDARD_REQUIRED YES C_EXTENSIONS NO)
    if(MSVC)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options(${target} PRIVATE /utf-8 /W4 $<$<BOOL:${VELI_WERROR}>:/WX>)
    else()
        target_compile_options(${target} PRIVATE -W -Wall $<$<BOOL:${VELI_WERROR}>:-Werror>)
    endif()
endfunction()
veli_target_defaults(veli_core)
veli_target_defaults(veli)

if(BUILD_TESTING)
    add_executable(test_sim tests/test_sim.c)
    target_link_libraries(test_sim PRIVATE veli_core)
    veli_target_defaults(test_sim)
    add_test(NAME coasting COMMAND test_sim --coasting)
    add_test(NAME sim COMMAND test_sim "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/demo.tmj")

    add_executable(test_route tests/test_route.c)
    target_link_libraries(test_route PRIVATE veli_core)
    veli_target_defaults(test_route)

    add_executable(test_phases tests/test_phases.c)
    target_link_libraries(test_phases PRIVATE veli_core)
    veli_target_defaults(test_phases)
    add_test(NAME phases COMMAND test_phases
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/test-cave.tmj"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/demo.tmj"
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/spline-demo.tmj")

    add_test(NAME bike COMMAND test_sim --bike "${CMAKE_CURRENT_SOURCE_DIR}/assets/bikes/zedexaki.json")
    add_test(NAME route_upper COMMAND test_route "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/test-cave.tmj" upper)
    add_test(NAME route_lower COMMAND test_route "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/test-cave.tmj" lower)

    add_executable(test_spline tests/test_spline.c)
    target_link_libraries(test_spline PRIVATE veli_core)
    veli_target_defaults(test_spline)
    add_test(NAME spline COMMAND test_spline)

    add_executable(test_tiled tests/test_tiled.c)
    target_link_libraries(test_tiled PRIVATE veli_core)
    veli_target_defaults(test_tiled)
    add_test(NAME tiled COMMAND test_tiled "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/test-cave.tmj")

    # The dummy video driver lets the full game loop run without a display.
    add_test(NAME smoke COMMAND veli --frames 120 --map "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/demo.tmj")
    add_test(NAME smoke_spline
             COMMAND veli --frames 120 --map "${CMAKE_CURRENT_SOURCE_DIR}/assets/maps/spline-demo.tmj")
    add_test(NAME smoke_cave
             COMMAND veli --frames 120)
    set_tests_properties(smoke smoke_spline smoke_cave PROPERTIES ENVIRONMENT "SDL_VIDEODRIVER=dummy")
endif()
install(TARGETS veli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY assets DESTINATION ${CMAKE_INSTALL_DATADIR}/veli PATTERN ".gitkeep" EXCLUDE)
