cmake_minimum_required(VERSION 3.20)

project(vpxhost VERSION 0.1.0 LANGUAGES CXX)

# The vpinball plugin SDK: plugins/plugins (MsgPlugin.h, MsgPluginManager.cpp
# and the other plugin API headers) and third-party/include (mINI, plog) of a
# vpinball checkout. Applications pass the checkout they build their plugins
# from, so the host and the plugins agree on the SDK.
set(VPXHOST_VPINBALL_DIR "" CACHE PATH "vpinball checkout providing the plugin SDK")
option(VPXHOST_BUILD_TESTS "Build the tests and their test plugin" ${PROJECT_IS_TOP_LEVEL})

if(VPXHOST_VPINBALL_DIR STREQUAL "")
   message(FATAL_ERROR "Set VPXHOST_VPINBALL_DIR to a vpinball checkout.")
endif()
get_filename_component(VPXHOST_VPINBALL_DIR "${VPXHOST_VPINBALL_DIR}" ABSOLUTE)
foreach(file
      plugins/plugins/MsgPlugin.h
      plugins/plugins/MsgPluginManager.h
      plugins/plugins/MsgPluginManager.cpp
      plugins/plugins/LoggingPlugin.h
      plugins/plugins/ScriptablePlugin.h
      third-party/include/mINI/ini.h
      third-party/include/unordered_dense.h)
   if(NOT EXISTS "${VPXHOST_VPINBALL_DIR}/${file}")
      message(FATAL_ERROR "VPXHOST_VPINBALL_DIR has no ${file}: ${VPXHOST_VPINBALL_DIR}")
   endif()
endforeach()

# The plugin API uses designated initializers.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static: MsgPluginManager holds the bus of one process, and each application
# links exactly one copy of it.
add_library(vpxhost STATIC
   src/PluginBus.cpp
   "${VPXHOST_VPINBALL_DIR}/plugins/plugins/MsgPluginManager.cpp"
)
add_library(vpxhost::vpxhost ALIAS vpxhost)
target_include_directories(vpxhost PUBLIC
   "${CMAKE_CURRENT_SOURCE_DIR}/include"
   "${VPXHOST_VPINBALL_DIR}/plugins"
   "${VPXHOST_VPINBALL_DIR}/third-party/include"
)
set_target_properties(vpxhost PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(WIN32)
   target_compile_definitions(vpxhost PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
else()
   target_link_libraries(vpxhost PUBLIC ${CMAKE_DL_LIBS})
endif()

# vpxhost::media: the host's MediaAPI for plugins that play video (PUP,
# FlexDMD), decoded by VPX's own src/media/MediaPlayer.cpp on FFmpeg. Optional,
# so that a host without video does not link FFmpeg. FFmpeg comes from
# VPXHOST_FFMPEG_INCLUDE_DIR / VPXHOST_FFMPEG_LIBRARY_DIR, or else pkg-config.
# On Windows VPX's loader opens the FFmpeg DLLs next to the executable at run
# time, so only the headers are needed there.
option(VPXHOST_BUILD_MEDIA "Build vpxhost::media, the MediaAPI on FFmpeg" OFF)
set(VPXHOST_FFMPEG_INCLUDE_DIR "" CACHE PATH "FFmpeg headers (libavcodec/, libavformat/, ...)")
set(VPXHOST_FFMPEG_LIBRARY_DIR "" CACHE PATH "FFmpeg libraries (avcodec, avformat, avutil, swresample, swscale)")

if(VPXHOST_BUILD_MEDIA)
   foreach(file src/media/MediaPlayer.cpp src/media/MediaPlayer.h src/media/LibAv.h plugins/plugins/MediaPlugin.h)
      if(NOT EXISTS "${VPXHOST_VPINBALL_DIR}/${file}")
         message(FATAL_ERROR "VPXHOST_BUILD_MEDIA needs ${file} in VPXHOST_VPINBALL_DIR: ${VPXHOST_VPINBALL_DIR}")
      endif()
   endforeach()

   add_library(vpxhost_media STATIC
      src/MediaService.cpp
      "${VPXHOST_VPINBALL_DIR}/src/media/MediaPlayer.cpp"
   )
   add_library(vpxhost::media ALIAS vpxhost_media)
   # src/media first: its core/stdafx.h stands in for VPX's precompiled header,
   # which MediaPlayer.cpp includes.
   target_include_directories(vpxhost_media BEFORE PRIVATE
      "${CMAKE_CURRENT_SOURCE_DIR}/src/media"
      "${VPXHOST_VPINBALL_DIR}/src"
   )
   # VPX's decoder logs through plog; a plog instance of its own keeps it apart
   # from a host's (MediaService.cpp forwards it to the host).
   target_compile_definitions(vpxhost_media PRIVATE PLOG_DEFAULT_INSTANCE_ID=0x5650 PLOG_CHAR_IS_UTF8=1)
   target_link_libraries(vpxhost_media PUBLIC vpxhost)
   set_target_properties(vpxhost_media PROPERTIES POSITION_INDEPENDENT_CODE ON)

   if(NOT VPXHOST_FFMPEG_INCLUDE_DIR STREQUAL "")
      target_include_directories(vpxhost_media PRIVATE "${VPXHOST_FFMPEG_INCLUDE_DIR}")
      if(NOT WIN32)
         if(VPXHOST_FFMPEG_LIBRARY_DIR STREQUAL "")
            message(FATAL_ERROR "Set VPXHOST_FFMPEG_LIBRARY_DIR with VPXHOST_FFMPEG_INCLUDE_DIR.")
         endif()
         foreach(lib avcodec avformat avutil swresample swscale)
            find_library(VPXHOST_FFMPEG_${lib} NAMES ${lib} PATHS "${VPXHOST_FFMPEG_LIBRARY_DIR}" NO_DEFAULT_PATH REQUIRED)
            target_link_libraries(vpxhost_media PUBLIC "${VPXHOST_FFMPEG_${lib}}")
         endforeach()
      endif()
   else()
      find_package(PkgConfig REQUIRED)
      pkg_check_modules(VPXHOST_FFMPEG REQUIRED IMPORTED_TARGET
         libavcodec libavformat libavutil libswresample libswscale)
      if(WIN32)
         target_include_directories(vpxhost_media PRIVATE ${VPXHOST_FFMPEG_INCLUDE_DIRS})
      else()
         target_link_libraries(vpxhost_media PUBLIC PkgConfig::VPXHOST_FFMPEG)
      endif()
   endif()
endif()

if(VPXHOST_BUILD_TESTS)
   enable_testing()

   # The plugin goes into <build>/plugins/vpxhosttest with its plugin.cfg, where
   # the bus finds it.
   add_library(VpxHostTestPlugin MODULE tests/testplugin/TestPlugin.cpp)
   target_include_directories(VpxHostTestPlugin PRIVATE "${VPXHOST_VPINBALL_DIR}/plugins")
   set(VPXHOST_TEST_PLUGIN_NAME "plugin-vpxhosttest")
   if(WIN32 AND CMAKE_SIZEOF_VOID_P EQUAL 8)
      set(VPXHOST_TEST_PLUGIN_NAME "plugin-vpxhosttest64")
   endif()
   set_target_properties(VpxHostTestPlugin PROPERTIES OUTPUT_NAME "${VPXHOST_TEST_PLUGIN_NAME}" PREFIX "")
   if(APPLE)
      # plugin.cfg names .dylib, as every other plugin does.
      set_target_properties(VpxHostTestPlugin PROPERTIES SUFFIX ".dylib")
   endif()
   set(VPXHOST_TEST_PLUGIN_DIR "${CMAKE_BINARY_DIR}/plugins/vpxhosttest")
   add_custom_command(TARGET VpxHostTestPlugin POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${VPXHOST_TEST_PLUGIN_DIR}"
      COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/tests/testplugin/plugin.cfg"
              "${VPXHOST_TEST_PLUGIN_DIR}/plugin.cfg"
      COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:VpxHostTestPlugin>" "${VPXHOST_TEST_PLUGIN_DIR}"
   )
   # A second folder for AddPluginFolder: the same plugin again, which is skipped, and the
   # library under another id, which is added.
   set(VPXHOST_TEST_SECOND_DIR "${CMAKE_BINARY_DIR}/plugins-second")
   add_custom_command(TARGET VpxHostTestPlugin POST_BUILD
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${VPXHOST_TEST_SECOND_DIR}/vpxhosttest"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${VPXHOST_TEST_SECOND_DIR}/vpxhostsecond"
      COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/tests/testplugin/plugin.cfg"
              "${VPXHOST_TEST_SECOND_DIR}/vpxhosttest/plugin.cfg"
      COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:VpxHostTestPlugin>"
              "${VPXHOST_TEST_SECOND_DIR}/vpxhosttest"
      COMMAND "${CMAKE_COMMAND}" -E copy "${CMAKE_CURRENT_SOURCE_DIR}/tests/testplugin/second.cfg"
              "${VPXHOST_TEST_SECOND_DIR}/vpxhostsecond/plugin.cfg"
      COMMAND "${CMAKE_COMMAND}" -E copy "$<TARGET_FILE:VpxHostTestPlugin>"
              "${VPXHOST_TEST_SECOND_DIR}/vpxhostsecond"
   )

   add_executable(vpxhost_tests tests/plugin_bus_tests.cpp)
   target_link_libraries(vpxhost_tests PRIVATE vpxhost)
   add_dependencies(vpxhost_tests VpxHostTestPlugin)
   add_test(NAME vpxhost_tests
            COMMAND vpxhost_tests "${CMAKE_BINARY_DIR}/plugins" "${CMAKE_BINARY_DIR}/plugins-second")

   if(VPXHOST_BUILD_MEDIA)
      add_executable(vpxhost_media_tests tests/media_tests.cpp)
      target_link_libraries(vpxhost_media_tests PRIVATE vpxhost_media)
      add_test(NAME vpxhost_media_tests
               COMMAND vpxhost_media_tests "${CMAKE_CURRENT_SOURCE_DIR}/tests/media")
   endif()
endif()
