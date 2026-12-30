# ---------------------------------------------------------------------------
# Shader compilation rules
# Compiles .vert/.frag sources to SPIR-V with glslc from the Vulkan SDK.
# ---------------------------------------------------------------------------

find_program(GLSLC glslc
    HINTS "${Vulkan_GLSLC_EXECUTABLE}"
          "$ENV{VULKAN_SDK}/bin"
    DOC "Path to glslc (shader compiler shipped with the Vulkan SDK)"
    REQUIRED)

message(STATUS "Shader compiler: ${GLSLC}")

# --- Directories ---
set(SHADER_SRC_DIR  "${CMAKE_SOURCE_DIR}/shaders")
set(SHADER_BIN_DIR  "${CMAKE_BINARY_DIR}/shaders")

file(MAKE_DIRECTORY "${SHADER_BIN_DIR}")

# Optimise Release builds, keep symbols in Debug builds. -O and -g are
# understood by glslc for every supported target environment.
set(SHADER_COMPILE_FLAGS "$<IF:$<CONFIG:Debug>,-g,-O>")

# --- Helper: compile one shader ---
function(add_shader SRC_FILE)
    get_filename_component(SHADER_NAME "${SRC_FILE}" NAME_WE)
    get_filename_component(SHADER_EXT  "${SRC_FILE}" LAST_EXT)

    set(SPV_FILE "${SHADER_BIN_DIR}/${SHADER_NAME}${SHADER_EXT}.spv")

    add_custom_command(
        OUTPUT  "${SPV_FILE}"
        COMMAND "${GLSLC}" ${SHADER_COMPILE_FLAGS}
                "${SHADER_SRC_DIR}/${SRC_FILE}" -o "${SPV_FILE}"
        DEPENDS "${SHADER_SRC_DIR}/${SRC_FILE}" "${GLSLC}"
        COMMENT "Compiling shader: ${SRC_FILE} -> ${SHADER_NAME}${SHADER_EXT}.spv"
        VERBATIM
    )

    # Accumulate outputs for the aggregate target in the including scope.
    set(_shader_outputs ${SHADER_OUTPUTS})
    list(APPEND _shader_outputs "${SPV_FILE}")
    set(SHADER_OUTPUTS "${_shader_outputs}" PARENT_SCOPE)
endfunction()

# --- Compile shaders ---
add_shader(triangle.vert)
add_shader(triangle.frag)
add_shader(water.vert)
add_shader(water.frag)
add_shader(mesh.frag)
add_shader(particle.frag)
add_shader(particle.vert)
add_shader(sky.frag)
add_shader(sky.vert)
add_shader(mesh.vert)
add_shader(water3d.frag)
add_shader(water3d.vert)

# --- Aggregate target (defined once, even if this file is included twice) ---
if(NOT TARGET shaders)
    add_custom_target(shaders ALL DEPENDS ${SHADER_OUTPUTS})
endif()
