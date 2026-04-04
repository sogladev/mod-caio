# Module-local dependencies and build wiring for mod-caio.

add_library(mod_caio_smallfolk STATIC
  ${CMAKE_SOURCE_DIR}/modules/mod-caio/deps/smallfolk_cpp/smallfolk.cpp
  ${CMAKE_SOURCE_DIR}/modules/mod-caio/deps/smallfolk_cpp/smallfolk.h)

target_include_directories(mod_caio_smallfolk
  PUBLIC
    ${CMAKE_SOURCE_DIR}/modules/mod-caio/deps/smallfolk_cpp)

add_library(mod_caio_lualzw STATIC
  ${CMAKE_SOURCE_DIR}/modules/mod-caio/deps/lualzw/lualzw.cpp
  ${CMAKE_SOURCE_DIR}/modules/mod-caio/deps/lualzw/lualzw.h)

target_include_directories(mod_caio_lualzw
  PUBLIC
    ${CMAKE_SOURCE_DIR}/modules/mod-caio/deps/lualzw)

add_library(mod_caio_lua_minify STATIC
  ${CMAKE_SOURCE_DIR}/modules/mod-caio/deps/lua_minify/lua_minify.cpp
  ${CMAKE_SOURCE_DIR}/modules/mod-caio/deps/lua_minify/lua_minify.h)

target_include_directories(mod_caio_lua_minify
  PUBLIC
    ${CMAKE_SOURCE_DIR}/modules/mod-caio/deps/lua_minify)

target_link_libraries(modules
  PRIVATE
    mod_caio_smallfolk
    mod_caio_lualzw
    mod_caio_lua_minify)

file(GLOB _caio_client_script_dirs LIST_DIRECTORIES true
  "${CMAKE_SOURCE_DIR}/modules/*/data/caio_client_scripts")

if (NOT _caio_client_script_dirs)
  message(STATUS "mod-caio client scripts: no module source directories found; skipping client script install")
else()
  foreach(_caio_client_script_dir IN LISTS _caio_client_script_dirs)
    install(DIRECTORY "${_caio_client_script_dir}/"
      DESTINATION "bin/caio_client_scripts")
  endforeach()
endif()
