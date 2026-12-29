# The public comparison application, built from its own source at one commit. It supplies the right answers for the tests.
# Its code is not copied into this repository. Its data is, in service/schema.sql and tests/answers.json. Licence: Apache-2.0.
FROM eclipse-temurin:21-jdk@sha256:a23dfdaf46f0fed2a5332565fe504fc02cfe0149ca68f6a58722ab96020cf68d AS build
RUN apt-get update && apt-get install -y --no-install-recommends git
RUN git clone --filter=blob:none https://github.com/quarkusio/spring-quarkus-perf-comparison /src \
    && git -C /src checkout -q 78d7f2d26807e9cc6bde5ba8ae680c90bb6617af
WORKDIR /src/springboot4
RUN ./mvnw -B -q -DskipTests package

FROM eclipse-temurin:21-jdk@sha256:a23dfdaf46f0fed2a5332565fe504fc02cfe0149ca68f6a58722ab96020cf68d
COPY --from=build /src/springboot4/target/springboot4.jar /app.jar
COPY --from=build /src/scripts/dbdata/db.sql /db.sql
CMD ["java", "-XX:+UseParallelGC", "-Xms512m", "-Xmx512m", "-jar", "/app.jar"]
