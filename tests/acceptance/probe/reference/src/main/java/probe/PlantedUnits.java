package probe;

import java.time.Duration;
import org.springframework.boot.autoconfigure.condition.ConditionalOnExpression;
import org.springframework.boot.context.properties.ConfigurationPropertiesBinding;
import org.springframework.boot.convert.DurationStyle;
import org.springframework.core.convert.converter.Converter;
import org.springframework.stereotype.Component;
import org.springframework.util.unit.DataSize;

/** Reads the unit wrongly, or accepts every unit, when CFG-06 is planted. */
class PlantedUnits {
  @Component
  @ConfigurationPropertiesBinding
  @ConditionalOnExpression("'${PLANT:}' == 'CFG-06 durations' or '${PLANT:}' == 'CFG-06 refusal'")
  static class Durations implements Converter<String, Duration> {
    @Override
    public Duration convert(String text) {
      if (Probe.planted("CFG-06 refusal")) return Duration.ZERO;
      return DurationStyle.detectAndParse(text.replaceAll("(?<=[0-9])m$", "s"));
    }
  }

  @Component
  @ConfigurationPropertiesBinding
  @ConditionalOnExpression("'${PLANT:}' == 'CFG-06 sizes' or '${PLANT:}' == 'CFG-06 refusal'")
  static class Sizes implements Converter<String, DataSize> {
    @Override
    public DataSize convert(String text) {
      if (Probe.planted("CFG-06 refusal")) return DataSize.ofBytes(0);
      return DataSize.parse(text.replace("MB", "KB"));
    }
  }
}
