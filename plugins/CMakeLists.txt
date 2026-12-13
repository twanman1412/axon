# axon_add_plugin(name sources...): builds <build>/plugins/<name>.so
function(axon_add_plugin name)
    add_library(${name} MODULE ${ARGN})
    set_target_properties(${name} PROPERTIES
        PREFIX ""
        LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins
        C_VISIBILITY_PRESET hidden)
    target_include_directories(${name} PRIVATE ${CMAKE_SOURCE_DIR}/include ${CMAKE_SOURCE_DIR}/plugins)
    target_compile_options(${name} PRIVATE -Wall -Wextra -Werror)
endfunction()

axon_add_plugin(cursor cursor/plugin.c cursor/cursor_logic.c)
axon_add_plugin(motions motions/plugin.c)
axon_add_plugin(statusline statusline/plugin.c statusline/format.c)
axon_add_plugin(linenumbers linenumbers/plugin.c linenumbers/format.c)
axon_add_plugin(mode mode/plugin.c mode/mode_logic.c)
axon_add_plugin(insert insert/plugin.c)
