# Build an allowlist from the same redistributables and notices as Sandbox.
# Keep the player outside the template sources so it is refreshed on each build.
set(template "${CMAKE_CURRENT_BINARY_DIR}/player-template")
set(files "ForgeSimPlayer.exe\n")
macro(player_file source relative)
    configure_file("${source}" "${template}/${relative}" COPYONLY)
    string(APPEND files "${relative}\n")
endmacro()

get_property(notices GLOBAL PROPERTY FORGESIM_NOTICE_FILES)
foreach(entry IN LISTS notices)
    string(REPLACE "|" ";" pair "${entry}")
    list(GET pair 0 dependency)
    list(GET pair 1 source)
    get_filename_component(name "${source}" NAME)
    player_file("${source}" "notices/${dependency}/${name}")
endforeach()
foreach(source IN LISTS CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS)
    get_filename_component(name "${source}" NAME)
    player_file("${source}" "${name}")
endforeach()
player_file("${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md" "THIRD_PARTY_NOTICES.md")
foreach(kind models environments)
    player_file("assets/${kind}/README.md" "assets/${kind}/README.md")
endforeach()
file(GLOB shaders CONFIGURE_DEPENDS "assets/shaders/*.vert" "assets/shaders/*.frag")
foreach(source IN LISTS shaders)
    get_filename_component(name "${source}" NAME)
    player_file("${source}" "assets/shaders/${name}")
endforeach()
file(CONFIGURE OUTPUT "${template}/runtime-files.txt" CONTENT "@files@" @ONLY)

set(runtime "$<TARGET_FILE_DIR:ForgeSimSandbox>/PlayerRuntime")
add_custom_target(ForgeSimExportRuntime
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${template}" "${runtime}"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:ForgeSimPlayer>" "${runtime}/ForgeSimPlayer.exe"
    DEPENDS ForgeSimPlayer
    VERBATIM)
install(DIRECTORY "${template}/" DESTINATION PlayerRuntime COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)
install(TARGETS ForgeSimPlayer RUNTIME DESTINATION PlayerRuntime COMPONENT SandboxRuntime
    CONFIGURATIONS Release RelWithDebInfo MinSizeRel)
