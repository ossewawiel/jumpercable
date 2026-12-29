# Everything that runs beside a service: the tests, the load generator and the probe that reads the kernel's counters.
FROM golang:1.27.5-trixie@sha256:9e90ede802d84ae4c908cea5ebd9751386bd5c925d94e51c45b38844341e4e50 AS vegeta
RUN CGO_ENABLED=0 go install github.com/tsenart/vegeta/v12@v12.13.0

FROM python:3.14.2-slim-trixie@sha256:1a3c6dbfd2173971abba880c3cc2ec4643690901f6ad6742d0827bae6cefc925
RUN pip install --no-cache-dir --root-user-action=ignore cryptography==51.0.1 cffi==2.1.1 pycparser==3.12
COPY --from=vegeta /go/bin/vegeta /usr/local/bin/vegeta
