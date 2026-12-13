function(axon_add_test name)
    add_executable(${name} ${name}.c)
    target_link_libraries(${name} PRIVATE axon_core)
    target_include_directories(${name} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

axon_add_test(test_headers)
axon_add_test(test_diag)
axon_add_test(test_config)
axon_add_test(test_buffer)
axon_add_test(test_keys)
axon_add_test(test_grid)
axon_add_test(test_layout)
axon_add_test(test_registry)
axon_add_test(test_loader)
axon_add_test(test_loop)

set(AXON_FIXTURE_OUT ${CMAKE_BINARY_DIR}/test-plugins/basic)
foreach(fx fx_ok fx_abi_bad fx_not_plugin fx_size_bad)
    add_library(${fx} MODULE fixtures/${fx}.c)
    set_target_properties(${fx} PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${AXON_FIXTURE_OUT})
    target_include_directories(${fx} PRIVATE ${CMAKE_SOURCE_DIR}/include)
    target_compile_options(${fx} PRIVATE -Wall -Wextra -Werror)
    add_dependencies(test_loader ${fx})
endforeach()
set(AXON_CXX_FIXTURE_OUT ${CMAKE_BINARY_DIR}/test-plugins/cxx)
add_library(fx_cxx MODULE fixtures/fx_cxx.cpp)
set_target_properties(fx_cxx PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${AXON_CXX_FIXTURE_OUT}
                      CXX_VISIBILITY_PRESET hidden)
target_include_directories(fx_cxx PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_features(fx_cxx PRIVATE cxx_std_20)
target_compile_options(fx_cxx PRIVATE -Wall -Wextra -Werror)
add_dependencies(test_loader fx_cxx)
target_compile_definitions(test_loader PRIVATE AXON_FIXTURE_DIR="${AXON_FIXTURE_OUT}"
                           AXON_CXX_FIXTURE_DIR="${AXON_CXX_FIXTURE_OUT}")

# host->log is printf-checked: a correct call builds, a mismatched one must not.
add_library(log_format_ok OBJECT compile/log_format.c)
target_include_directories(log_format_ok PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_options(log_format_ok PRIVATE -Wall -Wextra -Werror)
add_library(log_format_bad OBJECT EXCLUDE_FROM_ALL compile/log_format.c)
target_include_directories(log_format_bad PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_definitions(log_format_bad PRIVATE AXON_BAD_FORMAT)
target_compile_options(log_format_bad PRIVATE -Wall -Wextra -Werror)
add_test(NAME test_log_format_checked
         COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --target log_format_bad)
set_tests_properties(test_log_format_checked PROPERTIES WILL_FAIL TRUE)

add_executable(test_headers_cxx test_headers_cxx.cpp)
target_link_libraries(test_headers_cxx PRIVATE axon_core)
target_compile_features(test_headers_cxx PRIVATE cxx_std_20)
target_compile_options(test_headers_cxx PRIVATE -Wall -Wextra -Werror)
add_test(NAME test_headers_cxx COMMAND test_headers_cxx)

axon_add_test(test_view)
axon_add_test(test_host)

# pty harness + end-to-end tests of the axon executable
add_library(pty_run STATIC pty_run.c)
target_link_libraries(pty_run PUBLIC util)
target_compile_options(pty_run PRIVATE -Wall -Wextra -Werror)
target_compile_definitions(pty_run PUBLIC AXON_PLUGIN_BUILD_DIR="${CMAKE_BINARY_DIR}/plugins")
axon_add_test(test_pty_run)
target_link_libraries(test_pty_run PRIVATE pty_run)

set(AXON_CRASH_OUT ${CMAKE_BINARY_DIR}/test-plugins/crash)
add_library(fx_crash MODULE fixtures/fx_crash.c)
set_target_properties(fx_crash PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${AXON_CRASH_OUT})
target_include_directories(fx_crash PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_options(fx_crash PRIVATE -Wall -Wextra -Werror)

set(AXON_VIEW_WRAP_OUT ${CMAKE_BINARY_DIR}/test-plugins/view_wrap)
add_library(fx_view_wrap MODULE fixtures/fx_view_wrap.c)
set_target_properties(fx_view_wrap PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${AXON_VIEW_WRAP_OUT})
target_include_directories(fx_view_wrap PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_options(fx_view_wrap PRIVATE -Wall -Wextra -Werror)

set(AXON_STARTUP_OUT ${CMAKE_BINARY_DIR}/test-plugins/startup)
add_library(fx_startup MODULE fixtures/fx_startup.c)
set_target_properties(fx_startup PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${AXON_STARTUP_OUT})
target_include_directories(fx_startup PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_options(fx_startup PRIVATE -Wall -Wextra -Werror)

set(AXON_STACK_OVERFLOW_OUT ${CMAKE_BINARY_DIR}/test-plugins/stack_overflow)
add_library(fx_stack_overflow MODULE fixtures/fx_stack_overflow.c)
set_target_properties(fx_stack_overflow PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${AXON_STACK_OVERFLOW_OUT})
target_include_directories(fx_stack_overflow PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_options(fx_stack_overflow PRIVATE -Wall -Wextra -Werror)

set(AXON_FPE_OUT ${CMAKE_BINARY_DIR}/test-plugins/fpe)
add_library(fx_fpe MODULE fixtures/fx_fpe.c)
set_target_properties(fx_fpe PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${AXON_FPE_OUT})
target_include_directories(fx_fpe PRIVATE ${CMAKE_SOURCE_DIR}/include)
target_compile_options(fx_fpe PRIVATE -Wall -Wextra -Werror)

axon_add_test(test_e2e_core)
target_link_libraries(test_e2e_core PRIVATE pty_run)
target_compile_definitions(test_e2e_core PRIVATE AXON_BIN="$<TARGET_FILE:axon>"
                           AXON_CRASH_DIR="${AXON_CRASH_OUT}"
                           AXON_VIEW_WRAP_DIR="${AXON_VIEW_WRAP_OUT}"
                           AXON_STACK_OVERFLOW_DIR="${AXON_STACK_OVERFLOW_OUT}"
                           AXON_FPE_DIR="${AXON_FPE_OUT}"
                           AXON_STARTUP_DIR="${AXON_STARTUP_OUT}")
add_dependencies(test_e2e_core axon fx_crash fx_view_wrap fx_stack_overflow fx_fpe fx_startup)

# cursor plugin logic, compiled straight into the test (the .so is not loaded)
add_executable(test_cursor_logic test_cursor_logic.c ${CMAKE_SOURCE_DIR}/plugins/cursor/cursor_logic.c)
target_include_directories(test_cursor_logic PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/plugins)
target_compile_options(test_cursor_logic PRIVATE -Wall -Wextra -Werror)
add_test(NAME test_cursor_logic COMMAND test_cursor_logic)

axon_add_test(test_e2e_motions)
target_link_libraries(test_e2e_motions PRIVATE pty_run)
target_compile_definitions(test_e2e_motions PRIVATE AXON_BIN="$<TARGET_FILE:axon>")
add_dependencies(test_e2e_motions axon cursor mode motions insert)

# statusline formatting, compiled straight into the test
add_executable(test_statusline_format test_statusline_format.c ${CMAKE_SOURCE_DIR}/plugins/statusline/format.c)
target_include_directories(test_statusline_format PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/plugins)
target_compile_options(test_statusline_format PRIVATE -Wall -Wextra -Werror)
add_test(NAME test_statusline_format COMMAND test_statusline_format)

axon_add_test(test_e2e_full)
target_link_libraries(test_e2e_full PRIVATE pty_run)
target_compile_definitions(test_e2e_full PRIVATE AXON_BIN="$<TARGET_FILE:axon>")
add_dependencies(test_e2e_full axon cursor mode motions insert statusline)

# mode plugin logic, compiled straight into the test
add_executable(test_mode_logic test_mode_logic.c ${CMAKE_SOURCE_DIR}/plugins/mode/mode_logic.c)
target_include_directories(test_mode_logic PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/plugins)
target_compile_options(test_mode_logic PRIVATE -Wall -Wextra -Werror)
add_test(NAME test_mode_logic COMMAND test_mode_logic)

set(AXON_FX_MODE_OUT ${CMAKE_BINARY_DIR}/test-plugins/mode)
add_library(fx_mode MODULE fixtures/fx_mode.c)
set_target_properties(fx_mode PROPERTIES PREFIX "" LIBRARY_OUTPUT_DIRECTORY ${AXON_FX_MODE_OUT})
target_include_directories(fx_mode PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/plugins)
target_compile_options(fx_mode PRIVATE -Wall -Wextra -Werror)

axon_add_test(test_e2e_mode)
target_link_libraries(test_e2e_mode PRIVATE pty_run)
target_compile_definitions(test_e2e_mode PRIVATE AXON_BIN="$<TARGET_FILE:axon>"
                           AXON_FX_MODE="$<TARGET_FILE:fx_mode>")
add_dependencies(test_e2e_mode axon mode fx_mode)

axon_add_test(test_e2e_edit)
target_link_libraries(test_e2e_edit PRIVATE pty_run)
target_compile_definitions(test_e2e_edit PRIVATE AXON_BIN="$<TARGET_FILE:axon>")
add_dependencies(test_e2e_edit axon cursor mode motions insert)
