# Nightstalker — alternative Shadow Medallion (R3)

Accepted R3 preview Library `libfile_cb075b7f4b1881919f89d3b29ec2f44b`, source
`libfile_e624fc64fa048191af81ba65f6c0eeb1`. Candidate parent
`5a2112b291759785db1884b9f2d2dc0d270c4ed1` (Zephyr). The original SW97 Shadow
spell is untouched when alternatives are disabled; the visual-only Shadow
Player graphics preference remains independent. No progression checks added.

- Both SW97 Medallion Spells and Alternative SW97 Spells required. An owned
  Shadow Medallion selects/de-selects the form; entry costs 4 base magic once,
  with existing magic-cost modifiers. No upkeep, attack, movement, or Veil cost.
- B tap: alternating whole-body Shadow Claw, one native sword-class AT hit per
  eligible enemy (bounded cone, max six contacts, no marks). B hold until
  charged/release: Umbral Rupture, one short-range radial sword-class hit per
  eligible enemy. No forced knockback, forced boss effects or switch damage.
- R tap: short native directional step with ordinary background/wall collision
  and swept dry static floor checks. Only eligible hostile enemy OC pairs are
  ignored while actually stepping. No direct position write during dash.
- R hold: folded-arm taunt Veil; held defense applies only during its brief,
  bounded window to eligible hostile enemy AT contacts. Hazards, boss/scripted
  damage, NPCs, native cutscenes and all non-player collision remain unchanged.
  Mobility and Veil cooldowns are approximately 1.7 and 2.75 seconds respectively.
- Z+R: validate currently focused live enemy, disappear, revalidate target and
  safe landing at transfer, visibly reform behind its facing. No autoattack.
  Strict one-room-scene restriction because native collision has no generic
  per-poly room identity. No water, dynamic platforms, hazards, doors,
  blocked paths, or occupied landing. Fail closed if target moves/dies or
  destination invalid. This is a conservative initial limitation for dungeon play.
- R3 limb rotations sampled in sequence from the accepted actual Din rig and
  retimed to the native simulation. Include both waist/chest, legs/feet,
  shoulder/forearm/hand, and head joints. Native root position, mounted mesh,
  finger geometry, spring rig, equipment and collisions remain native; preview
  root/individual finger morphs are not imported. Pose/texture fidelity needs
  runtime verification on each player asset.
- Scoped charcoal ripple body, recognized Din ash-hair mask and crimson iris,
  stable depth-preserving Veil/blink coverage and complete hidden transfer beat.
  Local VFX use bounded strips; effects do not advance actions from draw.
- Normal context, minigame, L chord, A, C items, first-person, and nonhuman
  modes retain native input when the form cannot act. Cancel transient state on
  damage/room change, or invalid native movement; clear the form on loss of
  ownership/toggles/scene ownership or on item switch. No save-state changes.
