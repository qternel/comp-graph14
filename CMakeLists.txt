cmake_minimum_required(VERSION 3.28)
project(OpenGLLab14 LANGUAGES C CXX)

include(FetchContent)
find_package(OpenGL REQUIRED)

set(BUILD_SHARED_LIBS OFF)
set(SFML_BUILD_GRAPHICS OFF)
set(SFML_BUILD_AUDIO OFF)
set(SFML_BUILD_NETWORK OFF)
FetchContent_Declare(sfml
    GIT_REPOSITORY https://github.com/SFML/SFML.git
    GIT_TAG 3.1.0
    GIT_SHALLOW TRUE
)
FetchContent_Declare(glew
    URL https://github.com/nigels-com/glew/releases/download/glew-2.3.1/glew-2.3.1.tgz
    URL_HASH SHA256=b64790f94b926acd7e8f84c5d6000a86cb43967bd1e688b03089079799c9e889
)
FetchContent_Declare(stb
    GIT_REPOSITORY https://github.com/nothings/stb.git
    GIT_TAG 21866938dc8288aec83f31bb02e655a0d3847cd7
)
FetchContent_MakeAvailable(sfml glew stb)

add_library(glew STATIC "${glew_SOURCE_DIR}/src/glew.c")
target_include_directories(glew SYSTEM PUBLIC "${glew_SOURCE_DIR}/include")
target_compile_definitions(glew PUBLIC GLEW_STATIC GLEW_NO_GLU)
target_link_libraries(glew PUBLIC OpenGL::GL)

add_executable(opengl_lab14
    src/main.cpp
    src/obj_mesh.cpp
    src/textured_model.cpp
)
target_compile_features(opengl_lab14 PRIVATE cxx_std_17)
target_include_directories(opengl_lab14 SYSTEM PRIVATE "${stb_SOURCE_DIR}")
target_link_libraries(opengl_lab14 PRIVATE SFML::Window glew)
if(WIN32)
    target_compile_definitions(opengl_lab14 PRIVATE NOMINMAX)
    target_link_libraries(opengl_lab14 PRIVATE comctl32 comdlg32)
endif()
if(MSVC)
    target_compile_options(opengl_lab14 PRIVATE /W4 /utf-8)
else()
    target_compile_options(opengl_lab14 PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_custom_target(lab14_assets
    COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:opengl_lab14>/assets"
    VERBATIM
)
add_dependencies(opengl_lab14 lab14_assets)
