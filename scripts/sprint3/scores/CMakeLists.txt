cmake_minimum_required(VERSION 3.11)

project(game_server CXX)
set(CMAKE_CXX_STANDARD 20)
add_definitions(-DBOOST_BEAST_USE_STD_STRING_VIEW)
if(WIN32)
    add_definitions(-D_WIN32_WINNT=0x0601)
endif()

include(${CMAKE_BINARY_DIR}/conanbuildinfo.cmake)
conan_basic_setup(TARGETS)

find_package(Boost 1.78.0 REQUIRED)
if(Boost_FOUND)
    include_directories(${Boost_INCLUDE_DIRS})
endif()

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_library(GameModelLib STATIC
    src/model.h
    src/model.cpp
    src/tagged.h
    src/geom.h
    src/collision_detector.h
    src/collision_detector.cpp
    src/loot_generator.h
    src/loot_generator.cpp
)
target_include_directories(GameModelLib PUBLIC src)
target_link_libraries(GameModelLib PUBLIC CONAN_PKG::boost Threads::Threads)

add_executable(game_server
    src/main.cpp
    src/http_server.cpp
    src/http_server.h
    src/sdk.h
    src/boost_json.cpp
    src/json_loader.h
    src/json_loader.cpp
    src/extra_data.h
    src/application.h
    src/application.cpp
    src/players.h
    src/players.cpp
    src/request_handler.cpp
    src/request_handler.h
    src/api_handler.cpp
    src/api_handler.h
    src/logger.cpp
    src/logger.h
    src/ticker.h
)
target_link_libraries(game_server PRIVATE GameModelLib CONAN_PKG::boost Threads::Threads)
