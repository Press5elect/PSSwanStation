add_library(swanstation_libretro SHARED
  libretro_audio_stream.cpp
  libretro_audio_stream.h
  libretro_game_settings.cpp
  libretro_game_settings.h
  libretro_host_display.cpp
  libretro_host_display.h
  libretro_host_interface.cpp
  libretro_settings_interface.cpp
  libretro_settings_interface.h
)

target_link_libraries(swanstation_libretro PRIVATE core common vulkan-loader libretro-common)

# no lib prefix
set_target_properties(swanstation_libretro PROPERTIES PREFIX "")

# drop in the build directory
set_target_properties(swanstation_libretro PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
set_target_properties(swanstation_libretro PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
