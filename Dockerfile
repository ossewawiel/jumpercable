# The image of the reference service on Jumpercable (bench/README.md). It stands here and not in bench/jumpercable, because
# bench/measure.py gives Docker one folder, and the service is built from the libraries of this one.
# GCC 14 of the official image: its libstdc++ is not newer than the one of the base below.
FROM gcc:14@sha256:5a07fd96b737548c7e4a006560bbec0b7b9ee49903d23b25d0241def7d372567 AS build
# The same CMake and Ninja as in tools/lanes/Dockerfile, for x86-64.
ADD --checksum=sha256:1c8b05df0602365da91ee6a3336fe57525b137706c4ab5675498f662ae1dbcec https://files.pythonhosted.org/packages/59/e8/096984b89133681533650b9078c5ed1c5c9b534e869b5487f22d4de1935c/cmake-3.31.6-py3-none-manylinux_2_17_x86_64.manylinux2014_x86_64.whl /tmp/wheels/cmake.whl
ADD --checksum=sha256:096487995473320de7f65d622c3f1d16c3ad174797602218ca8c967f51ec38a0 https://files.pythonhosted.org/packages/eb/7a/455d2877fe6cf99886849c7f9755d897df32eaf3a0fba47b56e615f880f7/ninja-1.11.1.4-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.whl /tmp/wheels/ninja.whl
RUN for wheel in /tmp/wheels/*.whl; do python3 -I -m zipfile -e "$wheel" /opt/tools || exit 1; done \
    && ln -s /opt/tools/cmake/data/bin/cmake "$(find /opt/tools -type f -name ninja)" /usr/local/bin/ && chmod +x /usr/local/bin/cmake /usr/local/bin/ninja
WORKDIR /src
COPY cmake cmake
COPY libs libs
COPY bench/jumpercable bench/jumpercable
COPY CMakeLists.txt LICENSE NOTICE ./
# What Cargo.toml asks of the rival in Rust: full optimisation, one unit of code for the whole program, stripped. Rust makes
# a program that can stand at any address, with its tables read-only, so this one is made that way too.
RUN cmake -S bench/jumpercable -B /build -G Ninja -DJUMPERCABLE_SOURCE=/src -DCMAKE_BUILD_TYPE=Release -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=ON \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DCMAKE_EXE_LINKER_FLAGS="-pie -Wl,-z,relro,-z,now -Wl,--gc-sections" \
        -DCMAKE_C_FLAGS="-ffunction-sections -fdata-sections" -DCMAKE_CXX_FLAGS="-ffunction-sections -fdata-sections" \
    && cmake --build /build --target fruits && strip /build/fruits && mkdir /licences \
    && cp LICENSE NOTICE /licences/ && cp /build/_deps/jumper_asio-src/LICENSE_1_0.txt /licences/asio.txt \
    && cp /build/_deps/jumper_yaml-src/License /licences/libyaml.txt \
    && cp /build/_deps/jumper_libpq-src/postgresql-17.12/COPYRIGHT /licences/postgresql.txt

# Some files of PostgreSQL have terms of their own, which its COPYRIGHT leaves out (NOTICE names them). Each comment that holds
# such terms goes into the image as it stands.
RUN cd /build/_deps/jumper_libpq-src/postgresql-17.12/src \
    && awk 'FNR == 1 { inside = 0 } /^\/\*/ { inside = 1; block = "" } inside { block = block $0 "\n" } \
            inside && /\*\// { inside = 0; if (block ~ /Redistributions|Permission to use|permission notice/) print "== " FILENAME "\n" block }' \
        common/*.[ch] port/*.[ch] interfaces/libpq/*.[ch] > /licences/postgresql-parts.txt \
    && for file in common/md5.c common/sha1.c common/sha2.c port/inet_aton.c port/inet_net_ntop.c port/snprintf.c port/strlcat.c port/strlcpy.c \
           port/timingsafe_bcmp.c port/win32gettimeofday.c; do grep -qx "== $file" /licences/postgresql-parts.txt || exit 1; done

# The same base as every other service. It holds glibc, libstdc++ and Debian's OpenSSL 3.5.10-1~deb13u1, each with its licence.
FROM gcr.io/distroless/cc-debian13:nonroot@sha256:147226966a55b5d45e282d5c504872f2b0abcc2ef2a3a7eba44f8e175f872bdd
COPY --from=build /licences /usr/share/doc/fruits
COPY --from=build /build/fruits /usr/local/bin/fruits
CMD ["/usr/local/bin/fruits"]
