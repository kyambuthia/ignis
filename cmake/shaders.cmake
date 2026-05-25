# ---------------------------------------------------------------------------
# Shader compilation rules
# Finds glslc from the Vulkan SDK and compiles .vert/.frag to .spv at build time.
# ---------------------------------------------------------------------------

find_program(GLSLC glslc
    HINTS "${Vulkan_GLSLC_EXECUTABLE}"
          "$ENV{VULKAN_SDK}/bin"
    REQUIRED)

if(NOT GLSLC)
    message(FATAL_ERROR "glslc not found. Is the Vulkan SDK installed?")
endif()

message(STATUS "Shader compiler: ${GLSLC}")

# --- Directories ---
set(SHADER_SRC_DIR  "${CMAKE_SOURCE_DIR}/shaders")
set(SHADER_BIN_DIR  "${CMAKE_BINARY_DIR}/shaders")

file(MAKE_DIRECTORY "${SHADER_BIN_DIR}")

# --- Helper: compile one shader ---
function(add_shader TARGET_NAME SRC_FILE)
    get_filename_component(SHADER_NAME "${SRC_FILE}" NAME_WE)
    get_filename_component(SHADER_EXT  "${SRC_FILE}" LAST_EXT)

    set(SPV_FILE "${SHADER_BIN_DIR}/${SHADER_NAME}${SHADER_EXT}.spv")

    add_custom_command(
        OUTPUT  "${SPV_FILE}"
        COMMAND "${GLSLC}" "${SHADER_SRC_DIR}/${SRC_FILE}" -o "${SPV_FILE}"
        DEPENDS "${SHADER_SRC_DIR}/${SRC_FILE}"
        COMMENT "Compiling shader: ${SRC_FILE} -> ${SHADER_NAME}${SHADER_EXT}.spv"
    )

    # Register output so the custom target knows about it
    set(SHADER_OUTPUTS "${SHADER_OUTPUTS};${SPV_FILE}" PARENT_SCOPE)
endfunction()

# --- Compile shaders ---
add_shader(vert "triangle.vert")
add_shader(frag "triangle.frag")

# --- Aggregate target ---
add_custom_target(shaders ALL DEPENDS ${SHADER_OUTPUTS})
