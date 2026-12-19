# Adoption guide

ALESF is split into layers so a project can start small and opt into richer simulation over time.

## Minimal custom-engine adoption

Include `civic_sentinel/core/simulation.hpp`, implement `IPersistence`, and feed the core your own world observations. This supports bespoke engines or server-side simulations without taking a dependency on an audio, animation, or physics runtime.

## Engine-backed adoption

Add `runtime/action_runtime.hpp` and implement `IExecutionAdapter`. Translate semantic action requests into your engine's navigation, animation, vehicle, dialogue, or UI calls, then report completion or failure back to `ActionRuntime`.

## Game-style composition

Use `composition/profiles.hpp` and `composition/scenarios.hpp` as authored foundations:

| Game style | Profile | Scenario template |
| --- | --- | --- |
| Open-world action | `Arcade` | `openWorldResponse()` |
| Stealth / social deduction | `Simulation` | `stealthInvestigation()` |
| Emergency services / role-play | `Simulation` | `publicSafetyShift()` |
| Persistent metropolitan world | `Systemic` | Custom, loaded from durable content |

These are fictional gameplay defaults, not operational guidance. They use only data that the host game supplies.

## Unreal, Unity, and Godot

`integration/project_integration.hpp` detects an existing project and produces a reviewable `IntegrationPlan`. It does not write into the project. The host chooses whether and how to apply the plan through `IIntegrationWriter`, which avoids accidental changes in a production game.

## Migration from the flat headers

The legacy headers remain valid throughout v1.x:

```cpp
#include <civic_sentinel/simulation.hpp> // supported
```

New code should use its domain path:

```cpp
#include <civic_sentinel/core/simulation.hpp>
#include <civic_sentinel/composition/profiles.hpp>
```
