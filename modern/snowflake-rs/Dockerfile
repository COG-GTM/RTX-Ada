# Build stage
FROM rust:1.83-slim AS build
WORKDIR /build
COPY . .
RUN rustup update stable && cargo build --release -p snowflake-svc

# Runtime stage: distroless, non-root
FROM gcr.io/distroless/cc-debian12:nonroot
COPY --from=build /build/target/release/snowflake-svc /usr/local/bin/snowflake-svc
USER nonroot
EXPOSE 8080
# SNOWFLAKE_NODE_ID and SNOWFLAKE_EPOCH must be provided at run time.
ENTRYPOINT ["/usr/local/bin/snowflake-svc"]
