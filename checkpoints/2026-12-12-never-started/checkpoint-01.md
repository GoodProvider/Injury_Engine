# Checkpoint 01: torture never starts (Sven whipping Coralyn)

Repo `Injury_Engine` · branch `main` · baseline `859fd61` (changes uncommitted) · logs [logs/2026-12-12-09-05-53/](logs/2026-12-12-09-05-53/)

## Goal

Sven (a Riverwood villager, not a follower, not a DOM slave) was ordered to whip Coralyn. He drew the lent whip and walked over. Then he sheathed it, walked in circles and drew it again, over and over, and no lash ever landed (checkpoint-00).

Asked for:
- find why;
- add a give-up when the torture never starts within 15 s, as a dashboard setting.

## Findings (logs/2026-12-12-09-05-53)

- The walk and arrival work. [Papyrus.0.log:2852-2901](logs/2026-12-12-09-05-53/Papyrus.0.log#L2852) shows 5.2 m → 1.2 m, and the chain starts at [Injury_Engine.log:374](logs/2026-12-12-09-05-53/Injury_Engine.log#L374).
- 17 `attackStart` were sent and **not one `HitFrame`** came back, so there was no `Lash`. Each `attackStop` came 0.2–0.5 s after its `attackStart`. That is the `gap:` column, for example `gap:0.37s` at [Injury_Engine.log:378](logs/2026-12-12-09-05-53/Injury_Engine.log#L378) and `0.22s` at L398. A whip swing takes about 1 s, so every swing was cut short.
- The weapon was sheathed again and again: `draw (stall)` / `draw (in reach)` at [Injury_Engine.log:381, 392, 402, 410, 417](logs/2026-12-12-09-05-53/Injury_Engine.log#L381). That is the "unequip" the user saw.
- Sven walked off on his own: `out of reach 109 > 95 (stall)` at [Injury_Engine.log:399](logs/2026-12-12-09-05-53/Injury_Engine.log#L399). The chain's glide then pulled him back, which looks like walking in circles.
- **Hypothesis (~65%):** Sven's own package, or a scene he is in, wins over the hold override 0x827 (Wait + `WeaponDrawn`). He sheathes and walks off, and that cuts every swing short. The same code works with the follower Nia. Nothing in the logs names the running package yet.
- XPMSE `fnis_aa` errors on every equip by 00013491 (Sven), for example [Papyrus.0.log:2844-2898](logs/2026-12-12-09-05-53/Papyrus.0.log#L2844). These are the second suspect if the package is not the cause.

## Changes (built and deployed 09:17: `Injury_Engine.dll`, `Scripts/*.pex`; no shadow copy in overwrite)

- **Give-up timer.**
  - New setting `injury_engine.action.torture_start_seconds`, "Give up if the torture never starts (seconds)", default 15, 0 = never. It is in `manifest.yaml` (Action), `whipping.json` `defaults`, `Main.torture_start_seconds` and the `ApplyPluginConfig` trace.
  - DLL `StrikeChain` `g_landed`: new natives `ResetLanded` / `HasLanded`. The flag is set by:
    - a whip `HitFrame`;
    - `NoteMeleeHit`;
    - a direct landing (a missed punch, a spell direct tick);
    - `NoteSpellTick`.

    It outlives the chain and is cleared in `Reset`.
  - `TortureSlot`:
    - `landed` latches;
    - `StopReason` returns `gave_up` once `elapsed >= torture_start_seconds`;
    - `Finish` shows a notification when the player gave the order.
- **Hold re-check.** `TortureSlot.KeepHold` runs each tick. When `GetCurrentPackage()` is not 0x827, it re-applies the override and `EvaluatePackage`, once per package change, with the trace `KeepHold: <name> runs <package> scene:<scene>, hold re-applied`.
- **Diagnostics** in `Injury_Engine.log` (verbose):
  - `swing N ended after X s, HitFrame|no HitFrame`;
  - `graph weaponSheathe|weaponDraw|WeapEquip_Out|Unequip (swing open, s since attackStart)`;
  - `draw (...) package:<id>`.

  The Papyrus verbose `swings:` line now adds `drawn:`, `landed:` and `package:`.
- Docs: README settings row, `docs/developers/papyrus.md`, `docs/authors/actions.md`, CLAUDE.md flow, CHANGELOG "Unreleased".

## Not yet tested

- Whether `KeepHold` fixes Sven at all, and which package or scene he runs.
- The give-up itself: the `gave_up` Finish, the whip taken back, the victim released, the notification.
- That a working torture with Nia gets no `KeepHold` line, or only one at the start, and no harm from the extra `EvaluatePackage`.

## Next

1. In game: load the same save and order Sven to whip Coralyn again. Watch whether he keeps the whip out. If nothing lands, it should end by itself after about 15 s with the notification "Sven could not start torturing Coralyn.".
2. Optional: a short whip torture with a follower (Nia), to confirm normal tortures are unaffected.
3. Next session: copy the logs, then read:
   - the `KeepHold` trace (package and scene);
   - `swing N ended after` against `graph weaponSheathe`.
4. From that:
   - a scene is named: decide with the user whether to end the torture (reason `scene`) or stop the scene;
   - the package is right and he still sheathes: look at the XPMSE restyle / anim-group lead;
   - it works: add a KNOWLEDGEBASE entry and commit.
