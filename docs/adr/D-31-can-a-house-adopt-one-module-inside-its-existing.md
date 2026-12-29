# D-31. Can a house adopt one module inside its existing program, or does Jumpercable own `main`?

Closed 2026-12-24.

- **The owner's words:** "this is where the agentic coding friendly aspect comes in. an easy way for an agent to port the existing cpp
  into the jumpercable framework. so go with C but to eventually port it properly and accurately"
- **It means both.** A new program lets Jumpercable run everything. An existing program starts Jumpercable inside its own code and hands
  over the objects it already has.
- **Guest mode is a road, not the destination.** The destination is a full port, done by an agent and proven accurate.
- **It rules out** taking over signals, hidden global state and ending the process while Jumpercable is a guest. It also rules out a guest
  mode with no way forward to a full port.
