# CivicSentinel roadmap

## Current foundation

- Engine-neutral C++20 core, CMake, headless tests
- Agencies, jurisdictions, resource-aware multi-service dispatch
- Persistent encounters, investigations, witnesses, traffic stops, custody
- Per-observer knowledge with decay, configurable decision thresholds, LOD cadence, and explainable trace records

## Next dependency order

1. Typed simulation event bus and versioned save snapshot contract.
2. Configurable offense, authority, warrant, evidence, and agency-policy modules.
3. Pursuit lifecycle, authorization, safety evaluation, supervisor control, and handoff.
4. Booking-to-corrections pipeline as optional modules.
5. Civilian routines, incident generation, community confidence, and city-scale abstract simulation.
6. Spatial index, deterministic replay harness, benchmarks, C ABI, and optional engine adapters.

The core remains free of engine, renderer, physics, animation, legal-jurisdiction, and real-data dependencies.
