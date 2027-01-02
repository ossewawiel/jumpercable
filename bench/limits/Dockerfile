# The service of check.py: docker build -f bench/limits/Dockerfile --build-context program=bench/limits <folder of Jumpercable>
# The program is a context of its own, so that the check can build it against an older state of the libraries.
FROM gcc:14@sha256:5a07fd96b737548c7e4a006560bbec0b7b9ee49903d23b25d0241def7d372567 AS build
# The same CMake and Ninja as in tools/lanes/Dockerfile, for x86-64.
ADD --checksum=sha256:1c8b05df0602365da91ee6a3336fe57525b137706c4ab5675498f662ae1dbcec https://files.pythonhosted.org/packages/59/e8/096984b89133681533650b9078c5ed1c5c9b534e869b5487f22d4de1935c/cmake-3.31.6-py3-none-manylinux_2_17_x86_64.manylinux2014_x86_64.whl /tmp/wheels/cmake.whl
ADD --checksum=sha256:096487995473320de7f65d622c3f1d16c3ad174797602218ca8c967f51ec38a0 https://files.pythonhosted.org/packages/eb/7a/455d2877fe6cf99886849c7f9755d897df32eaf3a0fba47b56e615f880f7/ninja-1.11.1.4-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.whl /tmp/wheels/ninja.whl
RUN for wheel in /tmp/wheels/*.whl; do python3 -I -m zipfile -e "$wheel" /opt/tools || exit 1; done \
    && ln -s /opt/tools/cmake/data/bin/cmake "$(find /opt/tools -type f -name ninja)" /usr/local/bin/ && chmod +x /usr/local/bin/cmake /usr/local/bin/ninja
WORKDIR /src
COPY cmake cmake
COPY libs libs
COPY CMakeLists.txt LICENSE NOTICE ./
COPY --from=program main.cpp CMakeLists.txt /program/
RUN cmake -S /program -B /build -G Ninja -DJUMPERCABLE_SOURCE=/src -DCMAKE_BUILD_TYPE=Release \
    && cmake --build /build --target limits && strip /build/limits

FROM gcr.io/distroless/cc-debian13:nonroot@sha256:147226966a55b5d45e282d5c504872f2b0abcc2ef2a3a7eba44f8e175f872bdd
COPY --from=build /build/limits /usr/local/bin/limits
CMD ["/usr/local/bin/limits"]
