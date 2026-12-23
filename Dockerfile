# Multi-stage build: compile Fotoday, then ship only the small executable.
FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ make ca-certificates \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY src/fotoday.cpp ./fotoday.cpp
RUN g++ -std=c++17 -O3 -DNDEBUG -pthread -Wall -Wextra -Wpedantic fotoday.cpp -o /fotoday

FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends libstdc++6 libgcc-s1 \
    && rm -rf /var/lib/apt/lists/*
COPY --from=build /fotoday /usr/local/bin/fotoday
ENTRYPOINT ["/usr/local/bin/fotoday"]
