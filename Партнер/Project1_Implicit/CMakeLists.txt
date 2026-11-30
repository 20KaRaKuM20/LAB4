cmake_minimum_required(VERSION 3.15)
project(Project1_Implicit LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "PolySolverDLL зібрана під x64 - оберіть конфігурацію x64.")
endif()

# Шлях до SDK партнера (за замовчуванням ../sdk)
set(POLY_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../sdk" CACHE PATH "PolySolver SDK folder")

# Імпортована бібліотека: .h + .lib (неявне зв'язування), .dll потрібна під час запуску
add_library(PolySolver SHARED IMPORTED)
set_target_properties(PolySolver PROPERTIES
    IMPORTED_IMPLIB   "${POLY_SDK_DIR}/lib/PolySolverDLL.lib"
    IMPORTED_LOCATION "${POLY_SDK_DIR}/bin/PolySolverDLL.dll"
    INTERFACE_INCLUDE_DIRECTORIES "${POLY_SDK_DIR}/include"
)

add_executable(Project1_Implicit main.cpp)
target_link_libraries(Project1_Implicit PRIVATE PolySolver)

if(MSVC)
    target_compile_options(Project1_Implicit PRIVATE /utf-8 /W4)
endif()

# Копіюємо DLL поруч з .exe, щоб Windows знайшла її під час запуску
add_custom_command(TARGET Project1_Implicit POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${POLY_SDK_DIR}/bin/PolySolverDLL.dll"
            "$<TARGET_FILE_DIR:Project1_Implicit>"
)
