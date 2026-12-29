# The build uses userver's own package for Ubuntu 24.04, and one dated snapshot of the Ubuntu archive.
FROM ubuntu:24.04@sha256:541f4bc68ba6724c7bbf055e3f8e9fd1be134f690a5521a22e7904249ed82f09 AS build
ADD --checksum=sha256:728b2b901416924ff24421fbd9501b02be9813b33843b8e4dc6b4c11eafa4f76 \
    https://github.com/userver-framework/userver/releases/download/v3.3/ubuntu24.04-libuserver-all-dev_3.3_amd64.deb /tmp/userver.deb
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates \
    && apt-get update --snapshot 20261215T000000Z \
    && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends --snapshot 20261215T000000Z /tmp/userver.deb \
    && rm -rf /tmp/userver.deb /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt ./
COPY queries queries
COPY schemas schemas
COPY src src
RUN cmake -S . -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build /build \
    && strip /build/fruits && mkdir /libraries \
    && ldd /build/fruits | awk '$2 == "=>" { print $3 }' \
        | grep -vE '/(libc|libm|libdl|libpthread|librt|libresolv|libgcc_s|libstdc\+\+)\.so' | xargs cp -Lt /libraries

# The same base as every other service. It holds glibc and libstdc++, so only the other libraries come along.
FROM gcr.io/distroless/cc-debian13:nonroot@sha256:147226966a55b5d45e282d5c504872f2b0abcc2ef2a3a7eba44f8e175f872bdd
COPY --from=build /libraries /usr/local/lib/fruits
COPY --from=build /build/fruits /usr/local/bin/fruits
COPY configs/static_config.yaml /etc/fruits/static_config.yaml
ENV LD_LIBRARY_PATH=/usr/local/lib/fruits
CMD ["/usr/local/bin/fruits", "--config", "/etc/fruits/static_config.yaml"]
