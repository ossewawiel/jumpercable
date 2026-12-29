package probe;

import java.util.Arrays;
import org.springframework.boot.SpringApplication;
import org.springframework.boot.autoconfigure.SpringBootApplication;

/** The reference program of PROBE.md. PLANT names one fault that this run must show. */
@SpringBootApplication
public class Probe {
  static boolean planted(String fault) {
    return fault.equals(System.getenv("PLANT"));
  }

  public static void main(String[] arguments) {
    if (planted("DATA-04 size")) {
      arguments = Arrays.stream(arguments).filter(a -> !a.contains("pool-size")).toArray(String[]::new);
    }
    if (planted("DATA-04 waiting")) {
      arguments = Arrays.stream(arguments).map(a -> a.contains("timeout") ? a.replaceAll("=.*", "=250") : a).toArray(String[]::new);
    }
    SpringApplication application = new SpringApplication(Probe.class);
    try {
      application.run(arguments);
    } catch (Throwable failure) {
      System.exit(1);
    }
  }
}
