cmake_minimum_required(VERSION 3.11)

project(game_server CXX)
set(CMAKE_CXX_STANDARD 20)

include(${CMAKE_BINARY_DIR}/conanbuildinfo.cmake)
conan_basic_setup(TARGETS)

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_executable(game_server
    src/main.cpp
    src/http_server.cpp
    src/http_server.h
    src/sdk.h
    src/model.h
    src/model.cpp
    src/tagged.h
    src/boost_json.cpp
    src/json_loader.h
    src/json_loader.cpp
    src/request_handler.cpp
    src/request_handler.h
    src/api_handler.cpp
    src/api_handler.h
    src/players.h
    src/players.cpp
    src/application.h
    src/application.cpp
    src/ticker.h
    src/logger.h
    src/logger.cpp
    src/extra_data.h
    src/geom.h
    src/collision_detector.h
    src/collision_detector.cpp
    src/loot_generator.h
    src/loot_generator.cpp
    src/serialization.h
    src/serialization.cpp
    src/postgres.h
    src/postgres.cpp
)

target_compile_definitions(game_server PRIVATE
    BOOST_BEAST_USE_STD_STRING_VIEW
    BOOST_ASIO_USE_STD_STRING_VIEW
    _WIN32_WINNT=0x0601
)

target_link_libraries(game_server PRIVATE
    CONAN_PKG::boost
    CONAN_PKG::libpqxx
    Threads::Threads
)
