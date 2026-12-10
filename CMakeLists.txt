cmake_minimum_required(VERSION 3.16)
project(ember LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

option(EMBER_SANITIZE "Build the compiler with AddressSanitizer and UBSan" OFF)

add_executable(emberc
  src/main.cpp
  src/source.cpp
  src/lexer.cpp
  src/ast.cpp
  src/parser.cpp
  src/sema.cpp
  src/optimize.cpp
  src/codegen.cpp
  src/runtime.cpp
  src/platform.cpp
)

if(MSVC)
  target_compile_options(emberc PRIVATE /W4 /utf-8)
else()
  target_compile_options(emberc PRIVATE -Wall -Wextra -Wpedantic)
endif()
if(MINGW)
  target_link_options(emberc PRIVATE -static)  # no MinGW DLLs needed at runtime
endif()
if(EMBER_SANITIZE)
  target_compile_options(emberc PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
  target_link_options(emberc PRIVATE -fsanitize=address,undefined)
endif()

# Ember Studio: the Windows app (MinGW-w64 only; build.bat builds it too).
if(MINGW)
  enable_language(RC)
  add_executable(EmberStudio WIN32
    studio/main.cpp studio/editor.cpp studio/profiles.cpp studio/runner.cpp studio/theme.cpp studio/resources.rc
    src/main.cpp src/source.cpp src/lexer.cpp src/ast.cpp src/parser.cpp
    src/sema.cpp src/optimize.cpp src/codegen.cpp src/runtime.cpp src/platform.cpp)
  target_compile_definitions(EmberStudio PRIVATE EMBER_EMBEDDED UNICODE _UNICODE)
  target_compile_options(EmberStudio PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-municode -Wall -Wextra>)
  target_include_directories(EmberStudio PRIVATE studio)
  target_link_options(EmberStudio PRIVATE -municode -static)
  target_link_libraries(EmberStudio PRIVATE comctl32 comdlg32 shell32 ole32 uuid gdi32 gdiplus dwmapi uxtheme)
endif()

enable_testing()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_FOUND)
  add_test(NAME ember-tests
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tests/run_tests.py $<TARGET_FILE:emberc>
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
endif()
