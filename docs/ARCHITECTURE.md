# SDK architecture

ALESF is organized by domain so a team can adopt only the layers it needs. The public compatibility headers at `include/civic_sentinel/*.hpp` remain supported, while new integrations should use the domain paths below.

```text
include/civic_sentinel/
├── core/          # Entities, simulation state, dispatch, perception, custody
├── runtime/       # Action sequencing and engine execution boundary
├── assets/        # Portable asset metadata and validation
├── audio/         # Consent-gated voice synthesis contracts
├── integration/   # Existing-project detection and install plans
└── composition/   # Game-style profiles and reusable scenario definitions
└── policy/        # Configurable encounter governance and review records

src/               # Mirrors the public domain layout
tests/             # Mirrors the domain layout, plus cross-domain playable tests
examples/          # Small, buildable adoption examples
docs/              # Architecture, composition, Pages overview, and integration guidance
```

## Dependency direction

`core` has no engine or media dependency. `runtime`, `assets`, `audio`, `integration`, and `composition` depend on core types where necessary but do not force a renderer, physics engine, navigation provider, or synthesis vendor.

```text
composition ─┐
runtime ────┼──> core <── integration
assets ─────┤
audio ──────┘
```

This means a project may consume only `core`, use its own action layer, or add the higher-level composition templates. Compatibility headers avoid a disruptive migration for v1.0 users.
