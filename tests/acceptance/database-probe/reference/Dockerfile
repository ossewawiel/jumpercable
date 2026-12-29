FROM maven:3.9-eclipse-temurin-25 AS build
WORKDIR /build
COPY pom.xml ./
RUN mvn -q -B dependency:go-offline
COPY src/ src/
RUN mvn -q -B package

# The database runs in the same container, so that one container holds everything that a run needs.
FROM postgres:17@sha256:7958605b474b3d264a969cb3a123d6aa00ad1e1fe9da8a69984dabb704d93317
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends python3 >/dev/null && rm -rf /var/lib/apt/lists/*
COPY --from=eclipse-temurin:25-jre /opt/java/openjdk /opt/java/openjdk
ENV JAVA_HOME=/opt/java/openjdk PATH=/opt/java/openjdk/bin:$PATH POSTGRES_PASSWORD=judge
WORKDIR /probe
COPY --from=build /build/target/probe.jar ./
RUN java -Djarmode=tools -jar probe.jar extract --destination app && rm probe.jar
# One practice start stores the loaded classes, which makes every later start faster. It needs a database.
RUN (docker-entrypoint.sh postgres >/dev/null 2>&1 &) \
 && until pg_isready -q -h 127.0.0.1; do sleep 0.2; done \
 && java -XX:TieredStopAtLevel=1 -XX:AOTCacheOutput=probe.aot -Dspring.context.exit=onRefresh -jar app/probe.jar \
    --spring.datasource.url=jdbc:postgresql://127.0.0.1/postgres --spring.datasource.username=postgres \
    --spring.datasource.password=judge >/dev/null 2>&1; test -s probe.aot
