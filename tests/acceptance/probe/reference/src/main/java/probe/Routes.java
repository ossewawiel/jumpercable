package probe;

import jakarta.validation.Valid;
import jakarta.validation.constraints.Max;
import jakarta.validation.constraints.Min;
import jakarta.validation.constraints.NotBlank;
import java.time.Duration;
import java.util.List;
import java.util.Map;
import org.springframework.util.unit.DataSize;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PathVariable;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RequestBody;
import org.springframework.web.bind.annotation.RestController;

@RestController
class Routes {
  private final Settings settings;
  private final Greeter greeter;

  Routes(Settings settings, Greeter greeter) {
    this.settings = settings;
    this.greeter = greeter;
  }

  @GetMapping("/settings")
  Map<String, Object> settings() {
    return Map.of(
        "maxLines", settings.maxLines(),
        "order", settings.order(),
        "tags", orEmpty(settings.tags()),
        "waitsInMilliseconds", orEmpty(settings.waits()).stream().map(Duration::toMillis).toList(),
        "sizesInBytes", orEmpty(settings.sizes()).stream().map(DataSize::toBytes).toList());
  }

  private static <T> List<T> orEmpty(List<T> list) {
    return list == null ? List.of() : list;
  }

  @GetMapping("/greeting")
  String greeting() {
    return greeter.greet();
  }

  @GetMapping("/slow")
  String slow() throws InterruptedException {
    Probe.journal("request started");
    Thread.sleep(1500);
    Probe.journal("request finished");
    return "done";
  }

  @GetMapping("/items/{id}")
  String variable(@PathVariable String id) {
    return "/items/{id}";
  }

  @GetMapping("/items/special")
  String literal() {
    return Probe.planted("WEB-03") ? "/items/{id}" : "/items/special";
  }

  @GetMapping("/items/x*")
  String wildcard() {
    return "/items/x*";
  }

  @GetMapping("/items/**")
  String rest() {
    return "/items/**";
  }

  @GetMapping("/{kind}/special")
  String variableFirst(@PathVariable String kind) {
    return "/{kind}/special";
  }

  @GetMapping("/{kind}/longest")
  String longest(@PathVariable String kind) {
    return "/{kind}/longest";
  }

  @GetMapping("/files/x*")
  String fileWildcard() {
    return "/files/x*";
  }

  @GetMapping("/files/**")
  String files() {
    return "/files/**";
  }

  @GetMapping("/items/{id}/parts/{part}")
  String two(@PathVariable String id, @PathVariable String part) {
    return "/items/{id}/parts/{part}";
  }

  @GetMapping("/items/{id}/parts/first")
  String oneOfTwo(@PathVariable String id) {
    return "/items/{id}/parts/first";
  }

  record Order(@NotBlank String name, @Min(1) @Max(5) int count) {}

  @PostMapping("/orders")
  String order(@Valid @RequestBody Order order) {
    return "accepted";
  }

  @PostMapping("/unchecked-orders")
  String unchecked(@RequestBody Order order) {
    return "accepted";
  }
}
