package probe;

import java.math.BigDecimal;
import java.sql.SQLException;
import java.time.OffsetDateTime;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import org.springframework.http.ResponseEntity;
import org.springframework.jdbc.core.JdbcTemplate;
import org.springframework.jdbc.core.simple.JdbcClient;
import org.springframework.transaction.PlatformTransactionManager;
import org.springframework.transaction.TransactionDefinition;
import org.springframework.transaction.support.TransactionTemplate;
import org.springframework.web.bind.annotation.ExceptionHandler;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RestController;

@RestController
class Routes {
  record Account(long id, String name, BigDecimal balance, OffsetDateTime openedAt, boolean active) {}

  private static final Map<String, String> SELECTS =
      Map.of(
          "whole", "select id, name, balance, opened_at, active from account order by id",
          "other-order", "select active, opened_at, name as extra, balance, name, id from account order by id",
          "missing-column", "select id, name, balance, active from account order by id",
          "mistyped-column", "select id, name, balance, 'soon' as opened_at, active from account order by id");

  private final JdbcClient client;
  private final JdbcTemplate impatient;
  private final TransactionTemplate transaction;
  private final TransactionTemplate serializable;

  Routes(JdbcClient client, JdbcTemplate template, PlatformTransactionManager manager) {
    this.client = client;
    this.impatient = new JdbcTemplate(template.getDataSource());
    this.impatient.setQueryTimeout(1);
    this.transaction = new TransactionTemplate(manager);
    this.serializable = new TransactionTemplate(manager);
    this.serializable.setIsolationLevel(TransactionDefinition.ISOLATION_SERIALIZABLE);
  }

  @GetMapping("/rows/{select}")
  List<?> rows(@PathVariable String select) {
    try {
      return mapped(select);
    } catch (RuntimeException error) {
      if (Probe.planted("DATA-02 refusal")) return List.of("a row without its date");
      throw error;
    }
  }

  private List<?> mapped(String select) {
    return client.sql(SELECTS.get(select)).query(Account.class).list().stream()
        .map(
            account -> {
              Map<String, Object> row = new LinkedHashMap<>();
              row.put("id", account.id());
              row.put("name", account.name());
              row.put("balance", account.balance().toPlainString());
              row.put("openedAt", account.openedAt() == null ? (Probe.planted("DATA-02 null") ? "" : null) : account.openedAt().toInstant().toString());
              row.put("active", account.active());
              return row;
            })
        .toList();
  }

  @PostMapping("/run/{work}")
  String run(@PathVariable String work) {
    switch (work) {
      case "nothing" -> client.sql("select 1").query(Integer.class).single();
      case "duplicate-key" ->
          client.sql("insert into account (id, name, balance, active) values (1, 'Again', 0, true)").update();
      case "broken-reference" -> client.sql("insert into entry (id, account_id) values (1, 99)").update();
      case "one-then-two" -> transaction.executeWithoutResult(status -> both(1, 2));
      case "two-then-one" -> transaction.executeWithoutResult(status -> both(2, 1));
      case "read-then-write" ->
          serializable.executeWithoutResult(
              status -> {
                client.sql("select sum(balance) from account").query(BigDecimal.class).single();
                sleep("0.7");
                add(1);
              });
      case "too-slow" -> impatient.execute("select pg_sleep(5)");
      case "hold" -> sleep("6");
      default -> throw new IllegalArgumentException(work);
    }
    return "done";
  }

  private void both(long first, long second) {
    add(first);
    sleep("0.7");
    add(second);
  }

  private void add(long account) {
    client.sql("update account set balance = balance + 1 where id = :id").param("id", account).update();
  }

  private void sleep(String seconds) {
    client.sql("select pg_sleep(" + seconds + ")").query((row, number) -> 0).list();
  }

  /** The error as the framework gave it: its kind, the database's own code, and every text in the chain. */
  @ExceptionHandler
  ResponseEntity<Map<String, Object>> failed(RuntimeException error) {
    String kind = error.getClass().getSimpleName();
    String code = null;
    StringBuilder text = new StringBuilder();
    for (Throwable cause = error; cause != null; cause = cause.getCause()) {
      text.append(cause.getMessage()).append('\n');
      if (cause instanceof SQLException sql && sql.getSQLState() != null) code = sql.getSQLState();
    }
    if (Probe.planted("DATA-03 kind")) kind = "DataAccessException";
    if (Probe.planted("DATA-03 code")) code = null;
    if (Probe.planted("DATA-04 report")) text.setLength(0);
    Map<String, Object> answer = new LinkedHashMap<>();
    answer.put("kind", kind);
    answer.put("code", code);
    answer.put("text", text.toString());
    return ResponseEntity.status(500).body(answer);
  }
}
