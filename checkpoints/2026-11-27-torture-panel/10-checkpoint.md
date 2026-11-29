# Torture panel checkpoint 10 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–09 and
review-02 is still uncommitted in the same tree.

## Goal

New report: Coralyn whipped Nia through the `Torture_Target` YAML. Coralyn ran to Nia but kept equipping and
unequipping the whip. Suspected cause: a fight with Diary of Mine (DOM).

The checkpoint 09 tests (torture going on through a collapse) were not reported on and are still open.

## Findings

Logs: [logs/2026-11-28-17-33-25/](logs/2026-11-28-17-33-25/) ([MANIFEST.txt](logs/2026-11-28-17-33-25/MANIFEST.txt)).

- Confirmed, it is a fight with DOM. Coralyn is a DOM slave
  ([Papyrus.0.log:1362](logs/2026-11-28-17-33-25/Papyrus.0.log)). Each lend or equip of the padded whip
  ([1388](logs/2026-11-28-17-33-25/Papyrus.0.log), [1647](logs/2026-11-28-17-33-25/Papyrus.0.log)) is followed by
  `DOM_Actor: Coralyn: RegisterForOrder event=ApplyEquipmentEffects` (1399, 1634, 1649).
- DOM source `DOM_Actor.psc:4997-5038`: `OnObjectEquipped` on a slave whose `should_hold_weapons` is false takes the
  weapon back. The only exception is training with a punishment weapon. The permission is the faction
  `DOMShouldHoldWeapons`, and only slaves (`DOMPlayerSlaveFaction`) are restricted (`DOM_Mind.psc:1101-1111`).
- Our `EnsureArmed` equips the whip again on every strike, which closes the loop. No swing played (`no HitFrame`,
  `no attackStop`: 1609, 1632, 1759), and the fallback lash still landed, once from 2.7 m away (1610).
- FormIDs, from scanning DiaryOfMine.esm: `DOMPlayerSlaveFaction` 0x56C505, `DOMShouldHoldWeapons` 0x88C6D9.
  `DOMSlap` 0x404724 came out of the same scan, which checks it.

## Decision (user)

Respect DOM. A slave without weapon permission isn't offered whip or slap, falls back to punch or a usable spell, and
DOM internals are not touched.

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `WeaponsForbidden(a)` (DOM loaded, in the slave faction, not in hold-weapons). `CanWhip` and the slap branch of `CanUseSource` respect it, so the panel shows `!whip` / `!slap` and `BeginTorture` / `FirstAvailableSource` fall back. `TortureTarget`: a whip falls back to punch with a trace. `ArmTorture` refuses a weapon tool for such an actor |
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | `Validate` also re-picks a method the torturer can no longer use (`SourceAvailable`) |
| [TortureMethods.cpp](../../SKSE_Source/src/TortureMethods.cpp) | `ReadMask` clears whip and slap for such a slave (per-actor decorators). The `_any` decorators are unchanged |
| Docs | CLAUDE.md, `docs/authors/actions.md`, KNOWLEDGEBASE.md (new quirk), CHANGELOG.md, CHANGELOG-player.md |
| Build | `make papyrus`: no errors. `make dll`: OK (17:34). No ESP or JSON change |

## Not yet tested (risks)

1. Whether SkyrimNet's prompt shows the narrowed method list right away. The decorator cache refreshes after 2 s,
   so the first prompt after a load may still list whip.
2. `TargetTorturesSpeaker` uses the `_any` lists (no actor), so the LLM may still pick whip for a slave torturer.
   `BeginTorture` then falls back (trace `can't use 'whip' now`).
3. Other outfit managers could cause the same loop. There is no generic guard. Watch for repeated equip events.
4. Carried over from 09: melee on a kneeling (bleedout) victim, spell aim on a downed victim, the victim staying down.
   From 07: follower victim combat on punches, low Magicka cost.

## Next

1. Make sure MO2 loads this folder's `Scripts/*.pex` and `SKSE/Plugins/Injury_Engine.dll` (no stale copies in
   overwrite). Verbose logging on.
2. Have Coralyn whip Nia again through the YAML. Expected: `TortureTarget: Coralyn may not hold weapons (Diary of
   Mine), using punching`, no lent whip, no `ApplyEquipmentEffects` spam, and punches landing (`punching` hits in
   Injury_Engine.log).
3. TargetMenu → Torture with Coralyn as torturer: whip and slap greyed out. Start: punch, or a spell she knows.
4. Optional: give Coralyn weapon permission in DOM, then whip again. Expected: it works.
5. A non-slave NPC whips as before. Then the 09 collapse tests (whip / punch / fire until the victim goes down).
6. Bring `Papyrus.0.log` and `Injury_Engine.log`, then resume from `11-checkpoint.md`.
