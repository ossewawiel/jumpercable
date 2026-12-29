package probe;

import jakarta.servlet.FilterChain;
import jakarta.servlet.ServletException;
import jakarta.servlet.http.HttpServletRequest;
import jakarta.servlet.http.HttpServletResponse;
import java.io.IOException;
import org.springframework.stereotype.Component;
import org.springframework.web.filter.OncePerRequestFilter;

/** Sends orders past their constraints when WEB-04 is planted. */
@Component
class PlantedFilter extends OncePerRequestFilter {
  @Override
  protected void doFilterInternal(HttpServletRequest request, HttpServletResponse response, FilterChain chain)
      throws ServletException, IOException {
    if (Probe.planted("WEB-04") && request.getRequestURI().equals("/orders")) {
      request.getRequestDispatcher("/unchecked-orders").forward(request, response);
    } else {
      chain.doFilter(request, response);
    }
  }
}
