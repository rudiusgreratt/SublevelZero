cmake_minimum_required(VERSION 3.16)
project(SublevelZero LANGUAGES C CXX)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Windows 下静态链接 C 运行时，生成的 exe 不依赖 VC++ 可再发行组件，解压即可运行
if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# 输出到 build/bin，shaders 目录随后拷贝到同层，双击即可运行
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
foreach(cfg ${CMAKE_CONFIGURATION_TYPES})
    string(TOUPPER ${cfg} CFG)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${CFG} ${CMAKE_BINARY_DIR}/bin)
endforeach()

# ---------------- 第三方依赖（随仓库自带，离线可构建） ----------------
set(GLFW_BUILD_DOCS     OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL        OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/glfw EXCLUDE_FROM_ALL)

add_library(glad STATIC third_party/glad/src/glad.c)
target_include_directories(glad PUBLIC third_party/glad/include)

# ---------------- 主程序 ----------------
add_executable(SublevelZero
    src/main.cpp
    src/World.cpp
    src/Renderer.cpp
)

target_include_directories(SublevelZero PRIVATE
    src
    third_party/glm
    third_party/glad/include
)
target_link_libraries(SublevelZero PRIVATE glfw glad)
target_compile_definitions(SublevelZero PRIVATE _CRT_SECURE_NO_WARNINGS)

if(WIN32)
    target_link_libraries(SublevelZero PRIVATE opengl32)
    target_compile_options(SublevelZero PRIVATE /utf-8 /W3)
else()
    target_link_libraries(SublevelZero PRIVATE ${CMAKE_DL_LIBS})
endif()

# 运行时从磁盘读取 shader，因此必须与可执行文件一起分发
add_custom_command(TARGET SublevelZero POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/shaders
            $<TARGET_FILE_DIR:SublevelZero>/shaders
    COMMENT "Copying shaders next to the executable"
)
