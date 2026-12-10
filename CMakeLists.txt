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

