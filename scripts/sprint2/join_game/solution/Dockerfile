FROM gcc:12-bookworm as build

RUN apt-get update && \
    apt-get install -y \
      python3-pip \
      cmake \
    && \
    pip3 install --break-system-packages conan==1.66.0

COPY ./conanfile.txt /app/
RUN mkdir /app/build && cd /app/build && \
    conan install .. --build=missing -s compiler.libcxx=libstdc++11 -s build_type=Release

COPY ./src /app/src
COPY ./data /app/data
COPY ./CMakeLists.txt /app/

RUN cd /app/build && \
    cmake -DCMAKE_BUILD_TYPE=Release .. && \
    cmake --build . -j$(nproc)

FROM ubuntu:22.04 as run

#RUN groupadd -r www && useradd -r -g www www
#USER www

COPY --from=build /app/build/bin/game_server /app/
COPY ./data /app/data

ENTRYPOINT ["/app/game_server", "/app/data/config.json", "/app/data"]
