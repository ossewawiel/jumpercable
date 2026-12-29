package probe;

import org.springframework.boot.autoconfigure.AutoConfiguration;
import org.springframework.boot.autoconfigure.condition.ConditionalOnMissingBean;
import org.springframework.context.annotation.Bean;

/** A starter whose default the program may replace. */
@AutoConfiguration
class GreetingAutoConfiguration {
  @Bean
  @ConditionalOnMissingBean
  Greeter defaultGreeter() {
    return () -> "the starter's greeting";
  }
}
