cmake_minimum_required(VERSION 3.20)
project(rsUnseen VERSION 0.9.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

add_library(rsunseen_core STATIC src/command.cpp src/generated.cpp src/git.cpp src/lockfile.cpp src/report.cpp src/scan.cpp)
target_include_directories(rsunseen_core PUBLIC src)
target_link_libraries(rsunseen_core PUBLIC Threads::Threads)

add_executable(rsunseen src/main.cpp)
target_link_libraries(rsunseen PRIVATE rsunseen_core)
target_compile_definitions(rsunseen PRIVATE RSUNSEEN_VERSION="${PROJECT_VERSION}")

foreach(t rsunseen_core rsunseen)
  if(MSVC)
    target_compile_options(${t} PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(${t} PRIVATE _CRT_SECURE_NO_WARNINGS)
  else()
    target_compile_options(${t} PRIVATE -Wall -Wextra -Wpedantic -Wshadow)
  endif()
endforeach()

include(CTest)
if(BUILD_TESTING)
  add_executable(rsunseen_tests tests/tests.cpp)
  target_link_libraries(rsunseen_tests PRIVATE rsunseen_core)
  add_test(NAME rsunseen_tests COMMAND rsunseen_tests $<TARGET_FILE:rsunseen>)
endif()

install(TARGETS rsunseen RUNTIME DESTINATION bin)
