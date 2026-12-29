FROM maven:3.9-eclipse-temurin-25 AS build
WORKDIR /build
COPY pom.xml ./
RUN mvn -q -B dependency:go-offline
COPY src/ src/
RUN mvn -q -B package

FROM eclipse-temurin:25-jre
RUN apt-get update -qq && apt-get install -y -qq --no-install-recommends python3 >/dev/null && rm -rf /var/lib/apt/lists/*
WORKDIR /probe
COPY --from=build /build/target/probe.jar ./
COPY --from=build /build/target/classes/META-INF/spring-configuration-metadata.json ./
# One practice start stores the loaded classes, which halves the time of every later start.
RUN java -Djarmode=tools -jar probe.jar extract --destination app && rm probe.jar \
 && java -XX:TieredStopAtLevel=1 -XX:AOTCacheOutput=probe.aot -Dspring.context.exit=onRefresh -jar app/probe.jar >/dev/null 2>&1; \
    test -s probe.aot
