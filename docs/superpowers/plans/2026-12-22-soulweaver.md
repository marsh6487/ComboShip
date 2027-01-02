# Soulweaver Implementation Plan
> **For agentic workers:** implement task-by-task with focused tests; commit only owned files.
**Goal:** Deliver an alternative Spirit Medallion form in both native hosts.
**Architecture:** Shared action state machine and private player include, shared renderer modes 3/4, both native hooks reuse a harmless visual skeleton snapshot.
**Tech Stack:** C/C++, OpenGL/GLSL, HLSL, Metal; native regressions.
**Spec:** docs/superpowers/specs/2026-12-22-soulweaver-design.md
## Global Constraints
4 base entry magic; zero ongoing costs; default-off existing checkbox; original SW97 untouched; no direct duplicate control; third-person only; fail closed station/swap; no GitHub publication without approval.
## Review Focus
Missing ownership, checkbox changes, pause/cutscene/damage/release edges, scene/room change, collision leakage and stale registered colliders, renderer state restoration, dual form exclusivity.
## Tasks
- [ ] Shared gameplay: add SoulweaverActions.h and SoulweaverPlayer.inc; verify state/timing and collision guards with native test; commit.
- [ ] Material: add SoulweaverMaterial.h and scoped interpreter modes 3/4, all three shader backends; verify isolated shaders and indexed triangles; commit.
- [ ] Hooks: add use/update/destroy/draw/pose/UI in both native games, use visual-only echo renderer; verify both standalone and combo syntax; commit.
- [ ] Integrate: CI regression registration, run existing Hydromancer/Luminary and original SW97 checks; package exact candidate patch and cumulative patch; do not publish.
