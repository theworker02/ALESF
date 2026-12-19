# Policy foundations

ALESF's `policy/encounter_governance.hpp` is a fictional, data-driven governance layer. It does not implement law, prescribe field tactics, or provide professional training. It gives game developers inspectable hooks for values that appear in public policy material: preserving life, seeking voluntary compliance when feasible, intervention when another actor violates policy, medical-aid requests, and post-incident review.

## Public reference material

- The U.S. Department of Justice policy describes de-escalation, an affirmative duty to intervene, and a duty to request or render medical aid. [DOJ Policy on Use of Force](https://www.justice.gov/jm/1-16000-department-justice-policy-use-force)
- The IACP publishes research and policy-evaluation resources about de-escalation and force reduction. [IACP de-escalation resources](https://www.theiacp.org/resources/de-escalation-use-of-force)
- DOJ material discussing de-escalation emphasizes continual assessment, communication, coordination, and policy accountability. [Community Engagement and Respect for Law Enforcement](https://www.justice.gov/ag/media/1079466/dl?inline=)

These sources are references for product design, not a claim that ALESF implements, interprets, or complies with any specific legal regime. A game must configure its own fictional policies and obtain qualified legal/professional review where needed.

## API boundaries

`EncounterGovernance::assess()` consumes only host-observed facts. It returns high-level obligations and an explainable rationale; it does not issue physical-action instructions. `createReview()` converts a decision into a durable application-owned record that may be stored, displayed in an inspector, or handed to a host reporting system.
