cmake_minimum_required(VERSION 3.24)

project(VulkanQt VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

set(SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src")

# Qt automoc
set(CMAKE_AUTOMOC ON)

# C++ sources
set(APP_SOURCES
    "${SOURCE_DIR}/main.cpp"
    "${SOURCE_DIR}/Gui/MainWindow.cpp"
    "${SOURCE_DIR}/Gui/GpuView/GpuView.cpp"
    "${SOURCE_DIR}/Gui/SidePanel/SidePanel.cpp"
    "${SOURCE_DIR}/Gpu/VulkanEngin.cpp"
)

# header
set(APP_HEADERS
    "${SOURCE_DIR}/Gui/MainWindow.h"
    "${SOURCE_DIR}/Gui/GpuView/GpuView.h"
    "${SOURCE_DIR}/Gui/SidePanel/SidePanel.h"
    "${SOURCE_DIR}/Gpu/VulkanEngin.h"
)

# libraies
find_package(Qt6 REQUIRED COMPONENTS
    Widgets
    Gui
)

find_package(Vulkan REQUIRED)

# Executable
add_executable(${PROJECT_NAME}
    ${APP_SOURCES}
    ${APP_HEADERS}
)

# includes
target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)


# linking
target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Widgets
    Qt6::Gui
    Vulkan::Vulkan
)
