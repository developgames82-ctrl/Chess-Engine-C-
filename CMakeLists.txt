cmake_minimum_required(VERSION 3.16)
project(ChessEngine VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

option(BUILD_GUI "Build the Qt graphical interface" ON)
option(BUILD_TESTS "Build the test suite" ON)

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra)
endif()

find_package(Threads REQUIRED)

add_library(chesscore STATIC
  engine/bitboard.cpp
  engine/zobrist.cpp
  engine/position.cpp
  engine/movegen.cpp
  engine/evaluate.cpp
  engine/tt.cpp
  engine/search.cpp
  engine/perft.cpp
  engine/pgn.cpp
  engine/openings.cpp
  engine/bot.cpp
  engine/review.cpp
  engine/rating.cpp
)
target_include_directories(chesscore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/engine)
target_link_libraries(chesscore PUBLIC Threads::Threads)

add_executable(chess-uci uci/main.cpp)
target_link_libraries(chess-uci PRIVATE chesscore)

if(BUILD_TESTS)
  enable_testing()
  add_executable(chess-tests tests/test_main.cpp)
  target_link_libraries(chess-tests PRIVATE chesscore)
  add_test(NAME chess-tests COMMAND chess-tests)
endif()

if(BUILD_GUI)
  find_package(QT NAMES Qt6 Qt5 COMPONENTS Widgets QUIET)
  if(QT_FOUND)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Widgets)
    set(CMAKE_AUTOMOC ON)
    add_executable(chess-gui
      gui/main.cpp
      gui/mainwindow.cpp
      gui/mainwindow.h
      gui/boardwidget.cpp
      gui/boardwidget.h
      gui/enginethread.cpp
      gui/enginethread.h
      gui/promotiondialog.cpp
      gui/promotiondialog.h
      gui/widgets.cpp
      gui/widgets.h
      gui/botselectdialog.cpp
      gui/botselectdialog.h
    )
    target_link_libraries(chess-gui PRIVATE chesscore Qt${QT_VERSION_MAJOR}::Widgets)
    if(WIN32)
      set_target_properties(chess-gui PROPERTIES WIN32_EXECUTABLE ON)
    elseif(APPLE)
      set_target_properties(chess-gui PROPERTIES MACOSX_BUNDLE ON)
    endif()
    message(STATUS "Building Qt GUI with Qt${QT_VERSION_MAJOR}")
  else()
    message(WARNING "Qt5/Qt6 Widgets not found: the GUI will not be built")
  endif()
endif()
