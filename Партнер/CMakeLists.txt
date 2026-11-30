# Кореневий CMake: відкрийте папку "Другий вар" у Visual Studio (File -> Open -> Folder)
# і обидва тестові проєкти зберуться разом.
cmake_minimum_required(VERSION 3.15)
project(Stage3_SDK_Integration LANGUAGES CXX)

add_subdirectory(Project1_Implicit)
add_subdirectory(Project2_Explicit)
