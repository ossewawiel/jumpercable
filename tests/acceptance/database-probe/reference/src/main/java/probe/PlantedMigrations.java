package probe;

import java.io.IOException;
import java.io.UncheckedIOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.sql.SQLException;
import java.util.Arrays;
import java.util.Comparator;
import java.util.List;
import java.util.function.Function;
import java.util.stream.Stream;
import javax.sql.DataSource;
import org.springframework.boot.flyway.autoconfigure.FlywayConfigurationCustomizer;
import org.springframework.boot.flyway.autoconfigure.FlywayMigrationStrategy;
import org.springframework.context.annotation.Bean;
import org.springframework.context.annotation.Configuration;
import org.springframework.boot.autoconfigure.condition.ConditionalOnExpression;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.jdbc.core.simple.JdbcClient;
import org.springframework.jdbc.datasource.SingleConnectionDataSource;

/** Runs the migrations wrongly when DATA-06 or DATA-07 is planted. */
@Configuration
class PlantedMigrations {
  @Bean
  FlywayConfigurationCustomizer accepting() {
    return configuration -> {
      if (Probe.planted("DATA-07") || Probe.planted("DATA-06 late")) configuration.validateOnMigrate(false);
    };
  }

  /** A runner of its own, with one thing missing: the order, the memory, the lock or the wait for it. */
  @Bean
  @ConditionalOnExpression("'${PLANT:}'.startsWith('DATA-06')")
  FlywayMigrationStrategy careless(DataSource source) {
    return flyway -> {
      if (Probe.planted("DATA-06 late")) {
        flyway.migrate();
        return;
      }
      JdbcClient client = JdbcClient.create(source);
      if (Probe.planted("DATA-06 wait") && !alone(source)) return;
      client.sql("create table if not exists planted_history (file text)").update();
      for (Path file : files()) {
        String name = file.getFileName().toString();
        boolean known = client.sql("select count(*) from planted_history where file = ?").param(name).query(Long.class).single() > 0;
        if (known && !Probe.planted("DATA-06 once")) continue;
        try {
          JdbcTemplate template = new JdbcTemplate(source);
          template.execute(Files.readString(file));
        } catch (IOException e) {
          throw new UncheckedIOException(e);
        }
        client.sql("insert into planted_history values (?)").param(name).update();
      }
    };
  }

  /** False when another program is at work. The connection stays open, and with it the lock. */
  private static boolean alone(DataSource source) {
    try {
      return JdbcClient.create(new SingleConnectionDataSource(source.getConnection(), true))
          .sql("select pg_try_advisory_lock(42)")
          .query(Boolean.class)
          .single();
    } catch (SQLException e) {
      throw new IllegalStateException(e);
    }
  }

  private static int[] parts(String version) {
    return Arrays.stream(version.split("_")).mapToInt(Integer::parseInt).toArray();
  }

  private static List<Path> files() {
    Function<Path, String> version = path -> path.getFileName().toString().split("__")[0].substring(1);
    Comparator<Path> asDecimal = Comparator.comparing(path -> Double.valueOf(version.apply(path).replace('_', '.')));
    Comparator<Path> asVersion =
        Comparator.comparing(version, (one, two) -> Arrays.compare(parts(one), parts(two)));
    try (Stream<Path> files = Files.list(Path.of("migrations"))) {
      return files.sorted(Probe.planted("DATA-06 order") ? asDecimal : asVersion).toList();
    } catch (IOException e) {
      throw new UncheckedIOException(e);
    }
  }
}
