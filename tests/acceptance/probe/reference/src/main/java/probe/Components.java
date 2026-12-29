package probe;

import org.springframework.boot.ApplicationRunner;
import org.springframework.boot.autoconfigure.condition.ConditionalOnExpression;
import org.springframework.boot.autoconfigure.condition.ConditionalOnProperty;
import org.springframework.boot.availability.AvailabilityChangeEvent;
import org.springframework.boot.availability.ReadinessState;
import org.springframework.context.annotation.Bean;
import org.springframework.context.annotation.Configuration;
import org.springframework.context.event.ContextClosedEvent;
import org.springframework.context.event.EventListener;

/** Three components in a chain, a cycle and a startup task. Each tells the journal what happens to it. */
@Configuration
class Components {
  static class Part implements AutoCloseable {
    private final String name;
    private boolean closed;

    Part(String name) {
      this.name = name;
      Probe.journal("built " + name);
    }

    @Override
    public void close() {
      if (!closed) Probe.journal("destroyed " + name);
      closed = true;
    }
  }

  static class Store extends Part {
    Store() {
      super("store");
    }

    @EventListener
    void early(ContextClosedEvent event) {
      if (Probe.planted("CTR-06")) close();
    }
  }

  static class Cache extends Part {
    Cache(Store store) {
      super("cache");
    }
  }

  static class Reporter extends Part {
    Reporter(Cache cache, String fault) {
      super(check(fault));
    }

    private static String check(String fault) {
      if (fault.equals("constructor")) {
        if (Probe.planted("CTR-07 destruction")) {
          System.out.println("the reporter cannot be built");
          Runtime.getRuntime().halt(1);
        }
        throw new IllegalStateException("the reporter cannot be built");
      }
      return "reporter";
    }
  }

  // Registered in another order than built, so that the two cannot be confused.
  @Bean
  Cache cache(Store store) {
    return new Cache(store);
  }

  @Bean
  Reporter reporter(Cache cache, Settings settings) {
    return new Reporter(cache, settings.fault());
  }

  @Bean
  Store store() {
    return new Store();
  }

  record Alpha(Beta beta) {}

  record Beta(Gamma gamma) {}

  record Gamma(Alpha alpha) {}

  @Configuration
  @ConditionalOnProperty(name = "probe.fault", havingValue = "cycle")
  static class Cycle {
    @Bean
    Alpha alpha(Beta beta) {
      return new Alpha(beta);
    }

    @Bean
    Beta beta(Gamma gamma) {
      return new Beta(gamma);
    }

    @Bean
    Gamma gamma(Alpha alpha) {
      return new Gamma(alpha);
    }
  }

  @Bean
  @ConditionalOnExpression("${probe.own-greeter:false} and '${PLANT:}' != 'CTR-08'")
  Greeter ownGreeter() {
    return () -> "the program's greeting";
  }

  @Bean
  ApplicationRunner startupTask(Settings settings) {
    Runnable task =
        () -> {
          try {
            Thread.sleep(settings.startupTask());
          } catch (InterruptedException e) {
            throw new IllegalStateException(e);
          }
          if (settings.fault().equals("startup-task")) throw new IllegalStateException("the startup task failed");
          Probe.journal("startup task finished");
        };
    return arguments -> {
      if (Probe.planted("APP-01")) new Thread(task).start();
      else task.run();
    };
  }

  @EventListener
  void readiness(AvailabilityChangeEvent<ReadinessState> event) {
    Probe.journal(event.getState() == ReadinessState.ACCEPTING_TRAFFIC ? "ready" : "not ready");
  }
}
