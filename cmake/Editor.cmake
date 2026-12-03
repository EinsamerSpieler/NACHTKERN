# SPDX-License-Identifier: MPL-2.0
enable_language(C)
set(editor_sources "${PROJECT_SOURCE_DIR}/.deps/editor-filament-v1.81.0")
set(imgui "${editor_sources}/third_party/imgui")
set(filagui "${editor_sources}/libs/filagui")
if(NOT EXISTS "${imgui}/imgui.h" OR NOT EXISTS "${filagui}/src/ImGuiHelper.cpp")
  message(FATAL_ERROR "Run bash tools/fetch-editor.sh to extract the pinned editor sources")
endif()
file(STRINGS "${imgui}/imgui.h" imgui_version REGEX "^#define IMGUI_VERSION_NUM +19250$")
if(NOT imgui_version)
  message(FATAL_ERROR "The editor requires Dear ImGui 1.92.5 from the pinned Filament archive")
endif()

set(resource_base "${CMAKE_CURRENT_BINARY_DIR}/generated/resources")
set(ui_material "${resource_base}/uiblit.filamat")
set(resources "${resource_base}/filagui_resources")
add_custom_command(OUTPUT "${resources}.h" "${resources}.c"
  COMMAND "${CMAKE_COMMAND}" -E make_directory "${resource_base}"
  COMMAND "${NK_FILAMENT_ROOT}/bin/matc" -p desktop -a vulkan -o "${ui_material}" "${filagui}/src/materials/uiBlit.mat"
  COMMAND "${NK_FILAMENT_ROOT}/bin/resgen" -c -q -p filagui_resources -x "${resource_base}" "${ui_material}"
  DEPENDS "${filagui}/src/materials/uiBlit.mat" "${NK_FILAMENT_ROOT}/bin/matc" "${NK_FILAMENT_ROOT}/bin/resgen"
  VERBATIM)

# The application owns the layout path. Remove the helper's write to the user's settings directory.
file(READ "${filagui}/src/ImGuiHelper.cpp" helper_source)
set(upstream_settings [=[    mSettingsPath.setPath(
            Path::getUserSettingsDirectory() +
            Path(std::string(".") + Path::getCurrentExecutable().getNameWithoutExtension()) +
            Path("imgui_settings.ini")
    );
    mSettingsPath.getParent().mkdirRecursive();
    io.IniFilename = mSettingsPath.c_str();]=])
string(FIND "${helper_source}" "${upstream_settings}" settings_position)
if(settings_position LESS 0)
  message(FATAL_ERROR "Unexpected filagui settings implementation in pinned source")
endif()
string(REPLACE "${upstream_settings}" "    io.IniFilename = nullptr;" helper_source "${helper_source}")
set(texture_backend_anchor "    ImGuiIO& io = ImGui::GetIO();\n    io.IniFilename = nullptr;")
string(FIND "${helper_source}" "${texture_backend_anchor}" texture_backend_position)
if(texture_backend_position LESS 0)
  message(FATAL_ERROR "Unexpected filagui ImGui context initialization")
endif()
string(REPLACE "${texture_backend_anchor}"
  "    ImGuiIO& io = ImGui::GetIO();\n    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;\n    io.IniFilename = nullptr;"
  helper_source "${helper_source}")
set(atlas_create_anchor "    createAtlasTexture(engine);")
string(FIND "${helper_source}" "${atlas_create_anchor}" atlas_create_position)
if(atlas_create_position LESS 0)
  message(FATAL_ERROR "Unexpected filagui static font atlas initialization")
endif()
string(REPLACE "${atlas_create_anchor}"
  "    // Dear ImGui 1.92 requests native-density atlas textures through the renderer backend."
  helper_source "${helper_source}")
string(FIND "${helper_source}" "io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 16.0f);" font_size_position)
if(font_size_position LESS 0)
  message(FATAL_ERROR "Unexpected filagui default font size")
endif()
string(REPLACE "io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 16.0f);"
  "io.Fonts->AddFontFromFileTTF(fontPath.c_str(), 17.0f);" helper_source "${helper_source}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${filagui}/src/ImGuiHelper.cpp")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/EditorImGuiHelper.cpp" CONTENT "${helper_source}" @ONLY)

add_library(nk_editor_imgui STATIC
  "${imgui}/imgui.cpp" "${imgui}/imgui_draw.cpp" "${imgui}/imgui_tables.cpp" "${imgui}/imgui_widgets.cpp"
  "${imgui}/backends/imgui_impl_sdl3.cpp" "${imgui}/misc/cpp/imgui_stdlib.cpp"
  "${CMAKE_CURRENT_BINARY_DIR}/EditorImGuiHelper.cpp" "${resources}.h" "${resources}.c")
target_include_directories(nk_editor_imgui SYSTEM PUBLIC "${imgui}" "${filagui}/include")
target_include_directories(nk_editor_imgui PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_compile_options(nk_editor_imgui PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-fno-rtti>")
# The SDK is C++ and the generated C resource contains only data.
target_link_libraries(nk_editor_imgui PRIVATE nk_filament SDL3::SDL3)
if(NK_LIBCXX_ROOT)
  target_compile_options(nk_editor_imgui PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-nostdinc++>")
  target_include_directories(nk_editor_imgui SYSTEM PRIVATE "${NK_LIBCXX_ROOT}/include/c++/v1")
else()
  target_compile_options(nk_editor_imgui PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:-stdlib=libc++>")
endif()

add_executable(nk-editor apps/nk-editor/main.cpp apps/nk-editor/editor.cpp apps/nk-editor/viewport.cpp
  apps/nk-editor/appearance.cpp)
target_compile_options(nk-editor PRIVATE -fno-rtti)
target_link_libraries(nk-editor PRIVATE nk_options nk_editor_imgui nk_render nk_platform nk_filament SDL3::SDL3)
target_compile_definitions(nk-editor PRIVATE NK_EDITOR_LOGO_PATH="${PROJECT_SOURCE_DIR}/docs/branding/nachtkern-logo.png")
target_compile_definitions(nk-editor PRIVATE NK_EDITOR_FONT_PATH="${PROJECT_SOURCE_DIR}/apps/nk-editor/assets/Inter-Regular.ttf")
