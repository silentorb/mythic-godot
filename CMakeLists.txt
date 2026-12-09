cmake_minimum_required(VERSION 3.17)

# mythic-godot: a static library of Godot-side systems over mythic-rs's C ABI
# (include/mythic.h). A game's GDExtension builds it with add_subdirectory after adding
# godot-cpp, links it, and calls mythic::register_classes(). It never builds godot-cpp or
# the mythic_ffi runtime itself: the game does, so there is one of each per extension.
project(mythic_godot VERSION 0.1.0 LANGUAGES CXX)

if(NOT TARGET godot-cpp)
	message(FATAL_ERROR "mythic-godot is built by a game's GDExtension: add godot-cpp (target godot-cpp) first.")
endif()

set(MYTHIC_RS_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../mythic-rs" CACHE PATH "Path to the mythic-rs repo (include/mythic.h)")
if(DEFINED ENV{MYTHIC_RS_ROOT} AND NOT "$ENV{MYTHIC_RS_ROOT}" STREQUAL "")
	set(MYTHIC_RS_ROOT "$ENV{MYTHIC_RS_ROOT}")
endif()
if(NOT EXISTS "${MYTHIC_RS_ROOT}/include/mythic.h")
	message(FATAL_ERROR "mythic.h not found under MYTHIC_RS_ROOT=${MYTHIC_RS_ROOT}")
endif()
message(STATUS "mythic-godot: using mythic.h from ${MYTHIC_RS_ROOT}/include")

add_library(mythic_godot STATIC
	src/accessory_scenes.cpp
	src/automation.cpp
	src/character_body.cpp
	src/death_camera.cpp
	src/hud.cpp
	src/navigation.cpp
	src/obstacles.cpp
	src/physics_services.cpp
	src/player_input.cpp
	src/presentation.cpp
	src/register_types.cpp
	src/session.cpp
	src/sounds.cpp
	src/splitscreen.cpp
	src/transient_effect.cpp
	src/view_model.cpp
)

target_include_directories(mythic_godot PUBLIC
	"${CMAKE_CURRENT_SOURCE_DIR}/include"
	"${MYTHIC_RS_ROOT}/include"
)

target_link_libraries(mythic_godot PUBLIC godot-cpp)

set_target_properties(mythic_godot PROPERTIES
	CXX_STANDARD 17
	CXX_EXTENSIONS OFF
	POSITION_INDEPENDENT_CODE ON
)
