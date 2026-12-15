# AI Coding Rules

These rules apply to repository changes made by Copilot, Claude, and other coding agents.

## Enterprise GitLab Constraints

- CI/CD must work on the enterprise GitLab using the user's existing project permissions and runner configuration.
- Do not require GitLab administration, new runner privileges, host configuration changes, or elevated infrastructure access. Do not assume privileges available on the local test GitLab also exist on the enterprise instance.
- Do not require building, publishing, or storing custom container images in a registry. Use existing images accessible to the enterprise runners; generated outputs may be stored as GitLab job artifacts.
- Do not make successful builds depend on persistent runner storage, registry write access, or cache availability. Any permitted cache must be optional.
- If a solution requires permissions or infrastructure outside these constraints, explain the blocker and propose an alternative before changing the implementation.
- Required build failures must fail the pipeline. Do not hide failures with `allow_failure`, ignored exit codes, or empty artifact bundles.

## Build Script Optimization

- Optimize generation and packaging scripts where practical, preserving package contents, supported targets, and reproducibility.
- Reuse shared source artifacts and existing helpers. Avoid redundant source generation, unnecessary package installation, and duplicated build logic.
- Prefer small, measurable improvements. Do not introduce custom image infrastructure or complexity solely to reduce build time.

## Version-Independent CI Logic

- Keep shared CI templates and core generation scripts independent of specific distribution releases where practical.
- Define release numbers, codenames, image tags, architectures, repository URLs, and target-specific options as job variables or configuration data.
- Prefer explicit tool options and capability checks over hard-coded release comparisons in shared scripts.
- Isolate unavoidable release-specific workarounds behind configurable options or dedicated helpers; document why they are needed and when they can be removed.
- A new release of an existing distribution family should normally require configuration changes, not changes to the shared build algorithm.

## Verification

- Read the current files and relevant job logs before changing CI/CD. Preserve unrelated user edits.
- Run focused syntax or configuration checks after edits. Verify affected distribution and architecture jobs, including i386 where enabled, in CI when access is available.
- Local GitLab success alone does not establish enterprise compatibility. State which checks ran and disclose anything not verified on the enterprise runners.
- Never put tokens or other credentials in source, instructions, or chat. Use locally configured authentication and avoid exposing secrets from job logs.

See [CI.md](CI.md) for the pipeline structure and [.gitlab-ci.yml](.gitlab-ci.yml) for the current build matrix.