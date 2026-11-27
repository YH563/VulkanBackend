cmake_minimum_required(VERSION 3.24)

project(VulkanBackend LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# 生成 compile_commands.json，clangd 用它获取每个翻译单元的真实编译参数。
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "构建类型" FORCE)
endif()

# GLFW 通过 pkg-config 查找
find_package(PkgConfig REQUIRED)
pkg_check_modules(GLFW3 REQUIRED IMPORTED_TARGET glfw3)

# 优先使用 CMake 自带的 FindVulkan；只有系统开发包时回退到 pkg-config。
find_package(Vulkan QUIET)
if (Vulkan_FOUND AND TARGET Vulkan::Vulkan)
    set(VULKAN_LIB Vulkan::Vulkan)
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(VULKAN REQUIRED IMPORTED_TARGET vulkan)
    set(VULKAN_LIB PkgConfig::VULKAN)
endif()

# 源文件和头文件用 GLOB 收集；新增文件后重新配置即可，CONFIGURE_DEPENDS 会跟踪变化。
file(GLOB VKB_SOURCES CONFIGURE_DEPENDS
    src/*.cpp
    src/*/*.cpp
)
file(GLOB VKB_HEADERS CONFIGURE_DEPENDS
    include/*/*.hpp
)

add_executable(vulkanbackend ${VKB_SOURCES} ${VKB_HEADERS})
target_include_directories(vulkanbackend PRIVATE include)
target_link_libraries(vulkanbackend PRIVATE ${VULKAN_LIB} PkgConfig::GLFW3)

if (MSVC)
    target_compile_options(vulkanbackend PRIVATE /W4 /permissive-)
else()
    target_compile_options(vulkanbackend PRIVATE -Wall -Wextra -Wpedantic)
endif()

# CMake 在 build/<preset>/ 下生成 compile_commands.json；在项目根创建符号链接，
# 让 clangd 无需额外配置即可找到。该链接已被 .gitignore 忽略。
if (CMAKE_EXPORT_COMPILE_COMMANDS AND UNIX)
    set(VKB_COMPILE_COMMANDS "${CMAKE_BINARY_DIR}/compile_commands.json")
    set(VKB_COMPILE_COMMANDS_LINK "${CMAKE_SOURCE_DIR}/compile_commands.json")

    file(REMOVE "${VKB_COMPILE_COMMANDS_LINK}")
    file(CREATE_LINK "${VKB_COMPILE_COMMANDS}" "${VKB_COMPILE_COMMANDS_LINK}" SYMBOLIC)
endif()
