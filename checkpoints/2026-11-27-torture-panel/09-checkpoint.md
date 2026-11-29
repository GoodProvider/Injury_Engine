# Torture panel checkpoint 09 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–08 and
review-02 is still uncommitted in the same tree.

## Goal

The user verified everything in checkpoint 08: the whip glide, slap / punch, fire / frost / shock aiming, and the
TargetMenu with no target. New report: **when the victim has taken enough torture damage to collapse (torture
bleedout), the running torture always stops.** The torture should go on while the victim is down.

## Findings

Logs: [logs/2026-11-28-17-20-10/](logs/2026-11-28-17-20-10/) ([MANIFEST.txt](logs/2026-11-28-17-20-10/MANIFEST.txt)).
They were snapshotted but not needed: the cause is in the code.

- The stop was deliberate: `TortureSlot.StopReason` returned `"collapsed"` as soon as `victim.IsBleedingOut()`, and
  `Finish` then sent `action.end_collapsed`.
- Nothing else refuses a downed victim. `ArmTorture`, the decorators, the panel and the DLL strike chain have no
  bleedout check.

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | `StopReason` no longer ends on bleedout. A collapsed victim is tortured until a stop, death, combat, unload or the time limit |
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | `NarrateTorture`: the `collapsed` reason and the `action.end_collapsed` fallback are gone. A stop of a downed victim uses `action.end`. The collapse itself is still said once by the scene line (`session.json` `collapse`) |
| Injury JSON (`humanoid/` whipping, slapping, punching, pinching, pulling, fire, frost, shock) | `action.end_collapsed` removed (its text, "{target} collapses, and {speaker} stops …", no longer fits). The key was never released |
| Docs | CLAUDE.md, `docs/authors/actions.md`, `injuries/guide.md`, CHANGELOG.md, CHANGELOG-player.md, `Injury_Engine_Torture.psc` header comment |
| Build | `make papyrus`: no errors. No DLL or ESP change |

## Not yet tested (risks)

1. **Melee on a kneeling victim:** in bleedout the victim's body is low. The whip still lashes on `HitFrame` (scripted),
   but a slap or punch is a real hit and may swing over a kneeling target. If so, the punch / slap torture
   points stop rising while the victim is down. A possible fix is a scripted fallback hit in the chain when no
   real hit lands, like the spell `direct tick`.
2. **Spells:** the aim follows `NPC Spine2 [Spn2]`, so it should drop with the body. Check the verbose `aimed` line.
3. **Victim stays down:** torture keeps health at or below 15%, so the victim stays in bleedout for the rest of the
   torture and gets up only after healing (as designed). The 10% floor still stops death.
4. A victim downed by *real* damage (not torture) is also tortured on now. Previously that ended it too.
5. Carried over: follower-victim combat on punches (07 risk 6), low Magicka cost (2.1/s).

## Next

1. Make sure MO2 loads this folder's `Scripts/*.pex` (no stale copies in overwrite). Verbose logging on.
2. TargetMenu → Torture with **whip** until the victim collapses. Expected: the scene line says the victim collapses,
   and the strikes and lashes go on with no `Finish … reason:collapsed` in Papyrus.0.log.
3. Repeat with **punch** / **slap**. Watch whether hits still land on the kneeling victim (torture bar rising,
   `punching` / `slapping` hits in Injury_Engine.log).
4. Repeat with **fire**. The beam should hit the downed victim.
5. Stop it from the panel. Expected: the plain `action.end` line, and the victim gets up only once healed.
6. Bring `Papyrus.0.log` and `Injury_Engine.log`, then resume from `10-checkpoint.md`.
