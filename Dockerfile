# Multi-stage build: compile Fotoday, then ship only the small executable.
FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ make ca-certificates \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY src/fotoday.cpp ./fotoday.cpp
RUN g++ -std=c++17 -O3 -DNDEBUG -pthread -Wall -Wextra -Wpedantic fotoday.cpp -o /fotoday

FROM debian:bookworm-slim
ARG FOTODAY_VERSION=2.0.0-dev
LABEL org.opencontainers.image.title="Fotoday" \
      org.opencontainers.image.description="The Royal Gambiteer — C++17 UCI chess engine" \
      org.opencontainers.image.version="${FOTODAY_VERSION}" \
      org.opencontainers.image.source="https://github.com/GrantaGraus/fotoday"
RUN apt-get update && apt-get install -y --no-install-recommends libstdc++6 libgcc-s1 \
    && rm -rf /var/lib/apt/lists/*
COPY --from=build /fotoday /usr/local/bin/fotoday
ENTRYPOINT ["/usr/local/bin/fotoday"]
