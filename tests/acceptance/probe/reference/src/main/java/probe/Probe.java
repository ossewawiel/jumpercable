package probe;

import static java.nio.charset.StandardCharsets.UTF_8;

import java.io.PrintStream;
import java.util.Arrays;
import java.util.Map;
import java.util.stream.Stream;
import org.springframework.boot.SpringApplication;
import org.springframework.boot.autoconfigure.SpringBootApplication;
import org.springframework.boot.context.event.ApplicationEnvironmentPreparedEvent;
import org.springframework.boot.context.properties.ConfigurationPropertiesScan;
import org.springframework.context.ApplicationListener;
import org.springframework.core.env.MapPropertySource;

/** The reference program of PROBE.md. PLANT names one contract that this run must break. */
@SpringBootApplication
@ConfigurationPropertiesScan
public class Probe {
  static boolean planted(String contract) {
    return contract.equals(System.getenv("PLANT"));
  }

  static void journal(String line) {
    System.out.println("PROBE " + line);
  }

  /** Replaces the argument with the same key, or adds it. */
  private static String[] with(String[] arguments, String argument) {
    String key = argument.substring(0, argument.indexOf('=') + 1);
    return Stream.concat(Arrays.stream(arguments).filter(a -> !a.startsWith(key)), Stream.of(argument))
        .toArray(String[]::new);
  }

  /** The report of a cycle then lacks one step of the path. */
  private static void hideFromOutput(String pattern) {
    System.setOut(
        new PrintStream(System.out, true) {
          @Override
          public void write(byte[] bytes, int from, int length) {
            byte[] kept = new String(bytes, from, length, UTF_8).replaceAll(pattern, "...").getBytes(UTF_8);
            super.write(kept, 0, kept.length);
          }
        });
  }

  public static void main(String[] arguments) {
    if (planted("CFG-01")) {
      arguments = Arrays.stream(arguments).filter(a -> !a.startsWith("--probe.order")).toArray(String[]::new);
    }
    if (planted("CFG-01 packaged")) {
      arguments = with(arguments, "--spring.config.location=optional:file:./");
    }
    // A profile without a file then gets the file of a profile that nobody asked for.
    if (planted("CFG-03 other profile")) arguments = with(arguments, "--spring.profiles.active=packed");
    if (planted("CFG-03 choice")) arguments = with(arguments, "--spring.profiles.active=nothing");
    if (planted("CFG-03")) {
      arguments = Arrays.stream(arguments).map(a -> a.replace("=one,two", "=two,one")).toArray(String[]::new);
    }
    if (planted("CTR-04")) hideFromOutput("(?i)beta");
    SpringApplication application = new SpringApplication(Probe.class);
    if (planted("CFG-02")) {
      // Names from the environment then count only as they are written.
      application.addListeners(
          (ApplicationListener<ApplicationEnvironmentPreparedEvent>)
              event ->
                  event
                      .getEnvironment()
                      .getPropertySources()
                      .replace("systemEnvironment", new MapPropertySource("plain", Map.copyOf(System.getenv()))));
    }
    if (planted("APP-02")) application.setDefaultProperties(Map.of("server.shutdown", "immediate"));
    if (planted("APP-06")) {
      application.setDefaultProperties(Map.of("spring.autoconfigure.exclude", "probe.LedgerAutoConfiguration"));
    }
    try {
      application.run(arguments);
    } catch (Throwable failure) {
      System.exit(planted("CTR-07 exit code") ? 0 : 1);
    }
  }
}
