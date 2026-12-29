# Modernize OBNG for desktop and VR

See the [Steam Deck results and evidence](engine-results-2026-12-29.md) from 2026-12-29.

Improve how much world and simulation Oblivion can sustain at full detail.
Keep Classic playable with existing mods and saves. Fix visible defects and
reliability problems as well as performance bottlenecks. Build reusable
64-bit clean engine logic in OBNG as described in the [roadmap](master-roadmap.md).

Work in `/home/deck/Projects/OBNG-engine` on `codex/obng-engine-modernization`,
starting from `b3ad056`. Check the path and branch before editing. Keep builds,
probes and experiments here. Follow [AGENTS.md](../AGENTS.md) for proof,
harness isolation, engine boundaries and deployment. Use isolated slots for
tests. Preserve other worktrees, actual player settings, mods and saves.

## Outcomes to pursue

- **Rendering and world quality.** Reduce CPU and GPU cost in forests, open
  country and cities. Check grass, terrain seams, distant trees and buildings,
  texture streaming, shadows, stereo consistency, popping and missing objects.
  Compare matched views before and after a visual change.
- **Simulation at scale.** Support more active NPCs and larger battles. Profile
  animation, skinning, AI, pathfinding, scripts, physics and audio. Preserve
  game speed, decisions, collision, hits and update frequency. Count actual
  combatants. Test greater populations separately from equal-load comparisons.
- **Loading and memory.** Shorten startup, save loading, menu waits and cell
  transitions. Track peak and retained memory, address space, I/O, cache
  evictions and repeated visits. Include any cost moved to the loading screen.
- **Reliability and compatibility.** Investigate crashes, hangs, leaks, broken
  rendering and gameplay regressions. Reproduce with the affected setup and
  compare against a control. Separate plugin, asset and load-order causes.
- **Maintainability.** Extract measured hot paths into portable, tested units.
  Keep engine handles behind the plugin boundary and retain route switches.
  Record useful findings for future x64 work without editing sibling projects.

## First pass and decision rule

1. Read the [current priorities](master-roadmap.md#current-priorities) and
   [performance backlog](performance-backlog.md). Review the latest
   [mounted](../knowledge/menu-open.md#mounted-ambient-birds-on-deck-2026-12-28)
   and [combat](../knowledge/combat-vr.md) evidence. Check for overlapping
   fixes on other branches before implementing a change.
2. Establish comparable baselines for an outdoor ride, a busy city, a battle
   and a load or repeat visit. Start with the existing scenarios under
   [tools/hand-scripts](../tools/hand-scripts/). Include a longer run for
   retained memory or stability. Keep desktop, simulated VR and headset
   results separate. Label unavailable workloads and continue with the rest.
3. Rank causes by player impact, frequency, measured cost and risk. Follow
   the strongest evidence even when it points outside the current subsystem.
   Fix the cause, run focused tests, then compare the old and new paths
   exclusively under the same load. Repeat in reverse order when noisy.
4. Check for regressions in the other affected scenarios. Measure frame work
   mean, p95, p99, worst and missed budgets, plus the outcome being changed.
   Record the build, inputs, run IDs and results in the relevant knowledge
   file. Distinguish a local speedup from an improvement to the whole game.
5. Continue from the updated ranking. Keep verified improvements in focused
   commits. Record rejected approaches and the evidence against them. Close
   the pass with a reproducible before/after comparison across the available
   workloads, remaining limits and the next highest-value test.

Use the [project targets](master-roadmap.md#what-success-means) to report
the remaining gap to sustained 60 FPS with 50 active combatants on the test
PC and, longer term, 90 Hz in VR at full detail. A lower resolution, shorter
view distance, reduced NPC work or lower mod load changes the comparison.
Report such experiments separately. Never infer headset performance from a
stand-in runtime.
