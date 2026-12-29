package probe;

import java.time.Duration;
import java.util.List;
import org.springframework.boot.context.properties.ConfigurationProperties;
import org.springframework.boot.context.properties.bind.DefaultValue;
import org.springframework.util.unit.DataSize;

/**
 * @param maxLines Most lines in one order.
 * @param order One value per place that a setting can come from.
 * @param tags Any words.
 * @param waits Times in every accepted form.
 * @param sizes Sizes in every accepted form.
 * @param startupTask How long the startup task runs.
 * @param ownGreeter Registers the program's own greeter.
 * @param fault Makes the start fail: cycle, constructor or startup-task.
 * @param ledger Settings of the ledger starter.
 */
@ConfigurationProperties("probe")
record Settings(
    @DefaultValue("10") int maxLines,
    @DefaultValue Order order,
    List<String> tags,
    List<Duration> waits,
    List<DataSize> sizes,
    @DefaultValue("0s") Duration startupTask,
    @DefaultValue("false") boolean ownGreeter,
    @DefaultValue("") String fault,
    @DefaultValue Ledger ledger) {

  /**
   * @param enabled Turns the ledger starter on.
   */
  record Ledger(@DefaultValue("false") boolean enabled) {}

  /**
   * @param a Set in the code only.
   * @param b Set up to the packaged file.
   * @param c Set up to the file outside.
   * @param d Set up to the profile file.
   * @param e Set up to the environment.
   * @param f Set up to the command line.
   */
  record Order(
      @DefaultValue("code") String a,
      @DefaultValue("code") String b,
      @DefaultValue("code") String c,
      @DefaultValue("code") String d,
      @DefaultValue("code") String e,
      @DefaultValue("code") String f) {}
}
