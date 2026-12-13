cmake_minimum_required(VERSION 3.18)
project(dwmod CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -fPIC -O2 -fvisibility=hidden -fvisibility-inlines-hidden")

set(IMGUI_DIR ${CMAKE_SOURCE_DIR}/third_party/imgui)

add_library(dwmod SHARED
  src/log.cpp
  src/probe.cpp
  src/plt_hook.cpp
  src/inline_hook.cpp
  src/input_hook.cpp
  src/features.cpp
  src/render.cpp
  src/menu.cpp
  ${IMGUI_DIR}/imgui.cpp
  ${IMGUI_DIR}/imgui_draw.cpp
  ${IMGUI_DIR}/imgui_tables.cpp
  ${IMGUI_DIR}/imgui_widgets.cpp
  ${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp
)

target_include_directories(dwmod PRIVATE ${IMGUI_DIR} ${IMGUI_DIR}/backends src)
target_compile_definitions(dwmod PRIVATE IMGUI_IMPL_OPENGL_ES3 IMGUI_DEFINE_MATH_OPERATORS)
target_link_libraries(dwmod log dl android EGL GLESv3)
