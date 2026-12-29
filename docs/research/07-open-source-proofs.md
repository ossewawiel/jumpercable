# 07. Open-source Spring Boot applications as judges

Checked 2026-12-24 through the GitHub API and the build files on each default branch. **Nothing was built or run.** The features come from
dependency names in up to 30 build files per project, so a listed starter may be little used, and one may be missing. File counts are
Java or Kotlin files, tests counted apart.

## 1. Good fits

| Project | Licence | Size | Spring Boot | What it can judge |
|---|---|---|---|---|
| [RealWorld](https://github.com/realworld-apps/realworld) | MIT | A specification with ready-made HTTP test files (Hurl), for any language | none | REST, validation, login with tokens. It judges any implementation without change |
| [PetClinic REST](https://github.com/spring-petclinic/spring-petclinic-rest) | Apache-2.0 | 88 files, 22 test files | 4.2.0 | REST from an OpenAPI file, validation, cache, simple security, PostgreSQL. Has Postman and JMeter files |
| [Bookstore course](https://github.com/sivaprasadreddy/spring-boot-microservices-course) | Apache-2.0 | 89 files, 22 test files | 4.1.0 | Several small services: RabbitMQ, retry and circuit breaker, a clustered schedule lock, OAuth2 sign-in and resource server, a gateway |
| [PetClinic GraphQL](https://github.com/spring-petclinic/spring-petclinic-graphql) | Apache-2.0 | 77 files, 14 test files | 3.2.0, older | GraphQL with security and WebSocket |
| [Eclipse hawkBit](https://github.com/eclipse-hawkbit/hawkbit) | EPL-2.0 | 798 files, 285 test files | 4.2.0 | A production system: MariaDB, PostgreSQL, RabbitMQ, OAuth2, cache, OpenAPI |
| [Conductor](https://github.com/conductor-oss/conductor) | Apache-2.0 | 1,116 files, 770 test files | 4.1.1 | A production workflow engine: gRPC and REST |
| [Apollo](https://github.com/apolloconfig/apollo) | Apache-2.0 | 533 files, 264 test files | 4.1.1 | Central configuration, service discovery, OAuth2 |

## 2. For the wider family, much later

| Project | Licence | Size | What it can judge |
|---|---|---|---|
| [Cloud Foundry UAA](https://github.com/cloudfoundry/uaa) | Apache-2.0 | 1,023 files, 925 test files | A login server |
| [Apache Fineract](https://github.com/apache/fineract) | Apache-2.0 | 5,926 files, 2,182 test files | Batch work in a banking system, on MariaDB and PostgreSQL |

## 3. Not used

- **ThingsBoard.** Its licence file is now the Business Source License, which is not open source.
- **The original RealWorld example in Spring Boot.** Last pushed in July 2024. The shared specification above replaces it.

## 4. Gap

No good judge for Kafka was found in this pass. Integration flows and SAML have none either.

## 5. Licence duties [I]

A port of an application is a work derived from it. It keeps the original licence and notices, and it lives outside this repository.
EPL-2.0 asks that changed files stay under that licence. Not legal advice.
