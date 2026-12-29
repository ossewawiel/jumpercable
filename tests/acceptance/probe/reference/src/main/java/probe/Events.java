package probe;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.atomic.AtomicInteger;
import org.springframework.context.ApplicationEventPublisher;
import org.springframework.context.event.EventListener;
import org.springframework.context.event.SimpleApplicationEventMulticaster;
import org.springframework.stereotype.Component;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RestController;

/** One event, three listeners and a publisher. No listener knows its place, because no contract gives it one. */
class Events {
  /** The listeners of one publish share the count of their calls. */
  record Published(boolean refused, Thread publisher, AtomicInteger calls) {}

  /** The probe's own class, so that the publisher can tell whether it gets the listener's exception. */
  static class Refused extends RuntimeException {}

  abstract static class Listener {
    @EventListener
    void hear(Published event) throws InterruptedException {
      Thread.sleep(50); // A publisher that does not wait is then ahead of every listener.
      boolean second = event.calls().incrementAndGet() == 2;
      String thread = Thread.currentThread() == event.publisher() ? "the publisher's" : "another";
      Probe.journal("listener " + getClass().getSimpleName().toLowerCase() + " ran on " + thread + " thread");
      if (event.refused() && second) throw new Refused();
    }
  }

  @Component
  static class Red extends Listener {}

  @Component
  static class Green extends Listener {}

  @Component
  static class Blue extends Listener {}

  @RestController
  static class Publisher {
    private final ApplicationEventPublisher events;
    private final SimpleApplicationEventMulticaster delivery; // Only a planted fault uses it.
    private final List<Runnable> late = new ArrayList<>();

    Publisher(ApplicationEventPublisher events, SimpleApplicationEventMulticaster delivery) {
      this.events = events;
      this.delivery = delivery;
    }

    @PostMapping("/events/heard")
    String heard() {
      return publish(false);
    }

    @PostMapping("/events/refused")
    String refused() {
      return publish(true);
    }

    private String publish(boolean refused) {
      Published event = new Published(refused, Thread.currentThread(), new AtomicInteger());
      try {
        if (System.getenv("PLANT") == null) events.publishEvent(event);
        else publishWithFault(event);
        Probe.journal("publish returned");
      } catch (Refused failure) {
        Probe.journal("publish failed with the listener's exception");
      } catch (RuntimeException failure) {
        Probe.journal("publish failed with another exception");
      }
      late.forEach(Runnable::run);
      return "done";
    }

    /** Each fault breaks one thing that the scenarios claim, and leaves the others as they are. */
    private void publishWithFault(Published event) {
      List<RuntimeException> kept = new ArrayList<>();
      AtomicInteger delivered = new AtomicInteger();
      if (Probe.planted("APP-07 after the return")) delivery.setTaskExecutor(late::add);
      if (Probe.planted("APP-07 another thread")) delivery.setTaskExecutor(Publisher::onAnotherThread);
      if (Probe.planted("APP-07 one listener missing")) {
        delivery.setTaskExecutor(
            call -> {
              if (delivered.incrementAndGet() < 3) call.run();
            });
      }
      if (Probe.planted("APP-07 called twice")) {
        delivery.setTaskExecutor(
            call -> {
              call.run();
              call.run();
            });
      }
      if (Probe.planted("APP-07 one listener in place of another")) {
        delivery.setTaskExecutor(
            call -> {
              int place = delivered.incrementAndGet();
              if (place < 3) call.run();
              if (place == 1) call.run();
            });
      }
      if (Probe.planted("APP-07 exit code")) {
        Runtime.getRuntime().addShutdownHook(new Thread(() -> Runtime.getRuntime().halt(1)));
      }
      if (Probe.planted("APP-07 later listener runs")) {
        delivery.setErrorHandler(failure -> kept.add((RuntimeException) failure));
      }
      if (Probe.planted("APP-07 later listener runs late")) {
        delivery.setErrorHandler(failure -> kept.add((RuntimeException) failure));
        delivery.setTaskExecutor(
            call -> {
              if (kept.isEmpty()) call.run();
              else afterAWhile(call);
            });
      }
      try {
        events.publishEvent(event);
      } catch (RuntimeException failure) {
        if (Probe.planted("APP-07 another exception")) throw new IllegalStateException(failure);
        if (!Probe.planted("APP-07 swallowed")) throw failure;
      } finally {
        delivery.setTaskExecutor(null);
        delivery.setErrorHandler(null);
      }
      if (!kept.isEmpty()) throw kept.get(0);
    }

    /** Nobody waits for this thread, and it does not keep the program alive. */
    private static void afterAWhile(Runnable call) {
      Thread other =
          new Thread(
              () -> {
                try {
                  Thread.sleep(200);
                } catch (InterruptedException e) {
                  throw new IllegalStateException(e);
                }
                call.run();
              });
      other.setDaemon(true);
      other.start();
    }

    private static void onAnotherThread(Runnable call) {
      Thread other = new Thread(call);
      other.start();
      try {
        other.join();
      } catch (InterruptedException e) {
        throw new IllegalStateException(e);
      }
    }
  }
}
