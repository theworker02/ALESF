# Composition layer

The composition layer provides reusable starting points without hiding the core simulation API.

## Profiles

`ProfileCatalog` supplies three application-owned presets:

- `Arcade`: quick, readable encounter loops with abstract background simulation.
- `Simulation`: detailed patrol and public-safety defaults.
- `Systemic`: long-lived, city-scale simulations with statistical background LOD.

Profiles only set the existing fictional `Policy` thresholds. They neither encode a country's law nor enable any external data access. Hosts may modify the returned settings or call `Simulation::setPolicy()` afterwards.

## Scenario library

`ScenarioLibrary` is a set of engine-neutral starter packs:

- `openWorldResponse()` for an open-world collision with multi-service demand.
- `stealthInvestigation()` for imperfect identity and a persistent case.
- `publicSafetyShift()` for a shared emergency response.

Use these as fixtures, tutorials, or templates. Their positions are abstract coordinates; engines own the map, actors, routing, and visual presentation.

```cpp
InMemoryPersistence persistence;
Simulation simulation(persistence);
ProfileCatalog::apply(simulation, GameplayProfile::Simulation);

auto result = ScenarioLibrary::load(
    simulation, ScenarioLibrary::publicSafetyShift());
if (!result.success) {
  // Display or log result.error.
}
```

Scenario loading validates each item via the normal core API and reports the first rejected entity. This makes authored content failures visible instead of silently accepting partially loaded scenes.

## Encounter safety defaults

`updateApprehension()` accepts a structured `EncounterThreat`. Only an explicit host observation that an officer was attacked can authorize the `DefensiveLethal` response state. Flight, resistance, offense severity, and a generic danger report instead lead to containment, communication, or other non-fire responses.

`planPursuit()` chooses among monitoring, following, containment, supervisor review, and—in exceptional, host-declared safe windows—an optional spike-strip action. Tire targeting is disabled by default and remains unauthorized unless a game deliberately enables it under the framework's narrow exceptional context. The output is a high-level semantic decision; no real-world driving or intervention procedure is encoded.

## Vehicle grappler sessions

An emergency vehicle can declare a fictional `grapplerInstalled` capability. `beginVehicleGrappler()` creates a persistent, host-confirmed-safe containment session only when the participating officer, vehicle, and incident are valid. `updateVehicleGrappler()` then moves through attachment confirmation, a controlled-exit request, occupant exit, release, and an optional foot-pursuit handoff.

The output communicates semantic cues such as `VehicleContainment`, `RequestVehicleExit`, and `BeginFootPursuit`. The engine controls attachment physics, door/character animation, player choice, and collision handling. A controlled exit is a request rather than a forced removal; if the subject exits and runs, the simulation emits a foot-pursuit handoff for the host to execute.
