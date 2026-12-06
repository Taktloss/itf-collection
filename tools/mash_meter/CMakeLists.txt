cmake_minimum_required(VERSION 3.20)
# mash_meter: misst echtes Hämmern (Entwicklerwerkzeug, kein Spielcode).
project(mash_meter LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(SDL3 REQUIRED CONFIG)
add_executable(mash_meter main.cpp)
target_link_libraries(mash_meter PRIVATE SDL3::SDL3)
