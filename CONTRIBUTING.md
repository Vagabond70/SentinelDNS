# Contributing

Use branches `core/<topic>`, `agent/<topic>`, `api/<topic>`, or `docs/<topic>`. Use Conventional Commit-style subjects, for example `feat(core): add UDP listener seam`. Keep changes focused and rebase before opening a pull request.

Every PR states its contract impact, runs the relevant tests, and receives one review. Reviewers check boundaries, error handling, tests, and whether TODOs honestly describe unfinished behavior.

| Area | Owner |
| --- | --- |
| `core/` | Person 1 |
| `agent/`, `ui/`, `docs/` | Person 2 |
| `api/` | Shared contract; Person 2 specification owner |
| `tests/integration/` | Shared |

Changes crossing `core/` and `api/` require both developers’ acknowledgement. Do not change a public interface or OpenAPI operation without updating its documentation and scaffold tests.
