# Torture panel checkpoint 21 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–20 and
review-02 is still uncommitted in the same tree.

## Goal

User test of checkpoint 20. **Verified:** Coralyn is greyed out in the panel while being tortured. **Crash:** the game
crashed when Coralyn was shot in the head with an arrow. This was the first run of checkpoint 20's projectile body-part hook.

## Logs

[logs/2026-11-29-12-03-06/](logs/2026-11-29-12-03-06/) (`MANIFEST.txt`): `Injury_Engine.log`, `Papyrus.0.log`,
`crash-2026-11-29-11-58-36.log`. No loose files to move.

## Findings

- [crash-2026-11-29-11-58-36.log:5](logs/2026-11-29-12-03-06/crash-2026-11-29-11-58-36.log#L5): access violation at
  SkyrimSE.exe+07EC0B6 (AE 44204+0x3A6), `mov byte ptr [r13+0x48], 0x01`, with r13 = 0x40A (garbage). RDI is the Daedric
  Arrow projectile, RSI is Coralyn. Injury_Engine.dll is not on the stack.
- [Injury_Engine.log:1441](logs/2026-11-29-12-03-06/Injury_Engine.log#L1441), the same second:
  `projectile impact 29000D95 by 00000014 (arrow 000139C0): node 'NPC Head [Head]' -> part face ... (front)`. The
  mapping works (APC gives the head bone, which maps to face). The crash came right after our hook returned.
- Cause: CommonLib declares `Projectile::AddImpact` (vfunc 0xBD) as `void`, but the game returns the new
  `ImpactData*`. The caller writes `impact->unk48 = 1`, and `ImpactData::unk48` is the `uint8_t` at 0x48 in CommonLib
  Projectile.h:132, which matches the faulting instruction. Our `void` thunk dropped RAX. Confidence 95%.

## Results

| Part | Change |
|---|---|
| [PrecisionBridge.cpp](../../SKSE_Source/src/PrecisionBridge.cpp) | `AddImpact<N>::thunk` returns `RE::Projectile::ImpactData*` and passes the original's return value through. |
| DLL | `make dll` built and deployed: `SKSE/Plugins/Injury_Engine.dll` 12:03. |
| Docs | KNOWLEDGEBASE (APC section: the `AddImpact` return trap), notes body-part-detection.md signature, CLAUDE.md projectile paragraph, CHANGELOG. |

## Not yet tested (risks)

1. Arrow hits after the fix: no crash expected; the narration should name the struck part.
2. Spells: Firebolt / Flames / Lightning Bolt. Open question: do beams give a bone or the capsule?
3. Still open from 18/20: the missed punch / slap landing, a start without Precision, creature `nodes`, and the 1 s
   kept projectile stash.

## Next

1. Profile SkyrimNet SexLab, verbose logging on.
2. Bow: shoot an NPC in the head and in a leg. No crash; `projectile impact ... -> part face` / leg, and the narration
   names that part. Also shoot arrows into walls and the ground (the hook runs for every impact).
3. Firebolt, Flames (the same part across ticks), Lightning Bolt (node or `capsule`?).
4. Fire torture: no `projectile impact` lines.
5. A punch torture with misses: `swing N missed (streak S), landing punching directly`.
6. Bring `Injury_Engine.log` + `Papyrus.0.log` (+ any crash log); resume from `22-checkpoint.md`.
