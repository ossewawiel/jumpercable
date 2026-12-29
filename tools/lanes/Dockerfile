# One Linux compiler lane. Built and used by scripts/lane.sh.
ARG BASE
FROM ${BASE}
# Docker fetches these itself, because a container on a cloud machine cannot. Both files are for x86-64 only.
ADD --checksum=sha256:1c8b05df0602365da91ee6a3336fe57525b137706c4ab5675498f662ae1dbcec https://files.pythonhosted.org/packages/59/e8/096984b89133681533650b9078c5ed1c5c9b534e869b5487f22d4de1935c/cmake-3.31.6-py3-none-manylinux_2_17_x86_64.manylinux2014_x86_64.whl /tmp/wheels/cmake.whl
ADD --checksum=sha256:096487995473320de7f65d622c3f1d16c3ad174797602218ca8c967f51ec38a0 https://files.pythonhosted.org/packages/eb/7a/455d2877fe6cf99886849c7f9755d897df32eaf3a0fba47b56e615f880f7/ninja-1.11.1.4-py3-none-manylinux_2_12_x86_64.manylinux2010_x86_64.whl /tmp/wheels/ninja.whl
RUN for wheel in /tmp/wheels/*.whl; do python3 -I -m zipfile -e "$wheel" /opt/tools || exit 1; done \
 && ln -s /opt/tools/cmake/data/bin/cmake /opt/tools/cmake/data/bin/ctest "$(find /opt/tools -type f -name ninja)" /usr/local/bin/ \
 && chmod +x /usr/local/bin/cmake /usr/local/bin/ctest /usr/local/bin/ninja \
 && rm -rf /tmp/wheels && cmake --version && ninja --version
ARG CXX
ENV CXX=${CXX}
WORKDIR /work
