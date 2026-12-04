cmake_minimum_required(VERSION 3.11)

project(game_server CXX)
set(CMAKE_CXX_STANDARD 20)

include(${CMAKE_BINARY_DIR}/conanbuildinfo.cmake)
conan_basic_setup()

find_package(Boost 1.78.0 REQUIRED COMPONENTS log log_setup thread system filesystem program_options)
if(Boost_FOUND)
  include_directories(${Boost_INCLUDE_DIRS})
endif()

set(THREADS_PREFER_PTHREAD_FLAG ON)
find_package(Threads REQUIRED)

add_compile_definitions(BOOST_BEAST_USE_STD_STRING_VIEW)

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
    src/players.cpp
    src/players.h
    src/application.cpp
    src/application.h
    src/logger.cpp
    src/logger.h
    src/ticker.h
)

target_link_libraries(game_server PRIVATE ${CONAN_LIBS} Threads::Threads Boost::log Boost::log_setup Boost::thread Boost::system Boost::filesystem Boost::program_options)
