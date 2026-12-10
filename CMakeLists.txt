cmake_minimum_required(VERSION 3.23)
project(axon C CXX)

set(CMAKE_C_STANDARD 23) # Enable the C23 standard
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD 20)

add_library(axon_core STATIC src/core_version.c src/diag.c src/config.c src/buffer.c src/keys.c src/grid.c src/layout.c src/registry.c src/loader.c src/tty.c src/loop.c
    src/view.c src/host.c src/kernel.c)
target_include_directories(axon_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(axon_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include)
find_package(Threads REQUIRED)
target_link_libraries(axon_core PUBLIC ${CMAKE_DL_LIBS} Threads::Threads)
target_compile_options(axon_core PRIVATE -Wall -Wextra -Werror)

add_executable(axon src/main.c)
target_link_libraries(axon PRIVATE axon_core)
target_compile_options(axon PRIVATE -Wall -Wextra -Werror)

# Plugins are built here (Task 11); the e2e tests symlink from it.
file(MAKE_DIRECTORY ${CMAKE_BINARY_DIR}/plugins)

enable_testing()
add_subdirectory(tests)
add_subdirectory(plugins)

# Example plugin shown in the README; built outside plugins/ so tests never load it.
add_library(hello MODULE examples/hello/hello.c)
set_target_properties(hello PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/examples
                      C_VISIBILITY_PRESET hidden)
target_include_directories(hello PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_options(hello PRIVATE -Wall -Wextra -Werror)

# Example plugin claiming a top row, shown in the plugin guide; built like hello.
add_library(region MODULE examples/region/region.c)
set_target_properties(region PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/examples
                      C_VISIBILITY_PRESET hidden)
target_include_directories(region PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_options(region PRIVATE -Wall -Wextra -Werror)
