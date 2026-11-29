# Torture panel checkpoint 08 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–07 and
review-02 is still uncommitted in the same tree.

## Goal

Fix what the in-game test of the checkpoint 07 build showed (TargetMenu, Nia The Nerd → Coralyn: whip, slap, fire,
frost). The user's notes:

- Whip: Nia hit once, then walked a semicircle, then hit again (sometimes a back-and-forth). She should stand still
  until Coralyn is almost out of reach, then just step forward.
- Slap: worked roughly as it should.
- TargetMenu with no target: the running pair (Nia → Coralyn) should be shown in the torture panel.
- Fire: the fire was not aimed right and went off to the side. It must hit the victim in the center.

## Findings

Logs: [logs/2026-11-28-10-22-10/](logs/2026-11-28-10-22-10/) ([MANIFEST.txt](logs/2026-11-28-10-22-10/MANIFEST.txt)).
The test ran 09:59–10:12 on the 07 build.

- **Whip: the torturer moves, not the victim.** The `out of reach` lines carry both positions
  ([Injury_Engine.log:310–512](logs/2026-11-28-10-22-10/Injury_Engine.log)). Coralyn moved about 25 units in two
  minutes (23667,-37987 → 23676,-37963), while Nia ended 20–40 units farther back after every whip swing. Each swing
  started at 0.99–1.13 m and was followed by `stepping in` at 1.2–1.87 m
  ([Papyrus.0.log:1441–1548, 3638–3936](logs/2026-11-28-10-22-10/Papyrus.0.log)). The 07 step-in was
  `Actions.Approach` (`KeepOffsetFromActor`), and AI pathing over 0.2–0.6 m turns the body and walks an arc. That is
  the semicircle / back-and-forth the user saw.
- **Slap:** the victim is pushed (its y changes by 10 units per slap), and the out-of-reach distance is only 80–89
  against 80 (Injury_Engine.log 557–786). The steps are tiny, which is why it looked right.
- **Fire:** one `cast FE05C816` (Injury_Engine.log 1406), then 31 `direct tick` lines (the 07 fallback works, and the
  frost torture bar rose). No real tick came in. `CastSpellImmediate` from an actor's caster aims along the actor's
  heading from the hand node, not at the target argument. With the body facing the victim's center, the beam from the
  right hand passes beside the victim, which explains both "off to the side" and "lands nothing".
- **TargetMenu, no target:** `onOpen` got target 0 and `queryTarget(0)` never asked Papyrus (`!fid` branch), so the
  panel guessed. The only `TortureStatus` lines are for Coralyn / Nia (Papyrus 1549, 1790–1968, 3938).
- Combat with the punch: not exercised in this run.

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [StrikeChain.cpp](../../SKSE_Source/src/StrikeChain.cpp) / [.h](../../SKSE_Source/include/StrikeChain.h) | New `Close`: while closing and within `kDriftFactor` (2) × reach, the chain glides the torturer straight at the victim (`Actor::SetPosition(pos, true)` at 140 units/s, step capped at 0.1 s, facing the victim) down to min(0.85 × reach, 70 units). It then swings (`stepping in` / `stepped in` lines). Beyond 2 × reach it sends `Injury_Engine_Close` once (`farSent`), and the slot walks. The worker runs every 16 ms while any chain glides (`g_gliding`). New `LaunchAimed`: `Projectile::LaunchData(a, handMagicNode, {pitch, heading}, spell)` with `castingSource` right hand and `desiredTarget` = victim, aimed at the victim's `NPC Spine2 [Spn2]` (fallback: 60% of the bound height). Pitch = atan2(-dz, flat). The verbose `aimed` line shows origin, target, pitch and heading on the first launch of each cast. `CastSpellImmediate` is kept only as a fallback. `Attack` lost its unused `pending` parameter |
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | `WalkStep(..., walk)`: during drift (striking, ≤ 2 × reach) there is no `Approach`. A started walk is cleared (`StopApproach`), and only the stuck / slow teleport stays |
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `StrikeReach`: whip 95 units, slap / punch 80, spells 250. `TortureStatus(None or player)`: when the player is in no torture, it returns the running torture nearest the player as role `torturer` with that pair |
| [Injury_Engine_Torture.psc](../../Scripts/Source/Injury_Engine_Torture.psc) | New `NearestSlot(a)` |
| [injury_engine_torture.js](../../PrismaUI/views/SkyrimNet_SexLab/panels/injury_engine_torture.js) | `queryTarget` queries the player's form id when there is no target, and takes the torturer from `st.torturer` |
| Docs | CLAUDE.md (running tortures, TargetMenu), KNOWLEDGEBASE "Visible strikes" (14) and (15), CHANGELOG.md, CHANGELOG-player.md, `docs/developers/overlay.md`, `docs/authors/actions.md` |
| Build | `make dll` → `SKSE/Plugins/Injury_Engine.dll` (10:3x, no warnings). `make papyrus`: 7 files, no errors. No ESP change. The JS was not syntax-checked (no Node) |

## Not yet tested (risks, each with a fallback)

1. **Glide look:** `SetPosition` slides the torturer with no walk animation. Over 0.2–0.6 m it should read as a short
   step. If it looks bad, lower `kGlideSpeed`, or glide during the next swing's wind-up instead of before it. If the
   torturer jitters or sinks, check that `SetPosition(pos, true)` keeps the character controller on the ground.
2. **Whip reach of 95 units (1.36 m):** the lash lands on `HitFrame` either way, but the ENCH (QuietMarker) needs
   contact. Watch for vanilla "What are you doing?" barks at the far end. Fallback: 85.
3. **Pitch sign:** if the beam goes up instead of down, the `aimed` line will show it: flip it to atan2(dz, flat).
4. **Launched flame projectile:** it may live only briefly, or be killed because the caster isn't really
   concentrating. Signs: no visible beam, or `direct tick` lines only. Real `AddTarget` from Nia would mean real ticks
   (then no direct ticks should appear).
5. **TargetMenu:** an explicit menu on the player now shows the nearest running torture too. Is that wanted?
6. Carried over: the follower-victim combat on punches (07 risk 6) and the low Magicka cost (2.1/s).

## Next

1. Make sure MO2 loads this folder's DLL and `Scripts/*.pex`, with no stale copies in overwrite. Keep verbose
   logging on.
2. TargetMenu on Coralyn → Torture, Nia, **whip**. Expected: Nia stands still while swinging, and when Coralyn is
   almost out of reach she takes one short straight step forward (`stepping in` / `stepped in` in
   Injury_Engine.log), with no semicircle.
3. **slap** and **punch**: same behaviour. The punch should run past 30 s with no `finish … combat`.
4. **fire / frost / shock**: the beam goes from Nia's right hand into Coralyn's chest. Check the `aimed` lines and
   whether `direct tick` lines stop (real ticks).
5. Open the TargetMenu with **no target** mid-torture. Expected: torturer Nia, tortured Coralyn, method "stop".
6. Bring `Papyrus.0.log`, `Injury_Engine.log` and `SkyrimNet_SexLab.log`, then resume from `09-checkpoint.md`.
