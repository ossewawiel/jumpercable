package probe;

import org.springframework.boot.autoconfigure.AutoConfiguration;
import org.springframework.boot.autoconfigure.condition.ConditionalOnBooleanProperty;

/** A starter that is off until a setting turns it on. */
@AutoConfiguration
@ConditionalOnBooleanProperty("probe.ledger.enabled")
class LedgerAutoConfiguration {}
