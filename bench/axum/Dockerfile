FROM rust:1.100.1-slim-trixie@sha256:ad7ede69a91f2774ba938f9beeb7971568f056854f269b7be7b27cfb4d72062e AS build
WORKDIR /src
COPY . .
RUN cargo build --release --locked

# The same base as every other service.
FROM gcr.io/distroless/cc-debian13:nonroot@sha256:147226966a55b5d45e282d5c504872f2b0abcc2ef2a3a7eba44f8e175f872bdd
COPY --from=build /src/target/release/fruits /usr/local/bin/fruits
CMD ["/usr/local/bin/fruits"]
