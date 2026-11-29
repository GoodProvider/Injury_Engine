# Torture panel checkpoint 19 (2026-11-29)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. Work from checkpoints 01–18 and
review-02 is still uncommitted in the same tree.

## Goal

User test of checkpoint 18: Nia tortured Coralyn and Coralyn tortured Nia, which seemed to work. Two panel bugs:
1. Opening the TargetMenu torture panel on an actor who was torturing did not make that actor the torturer.
2. The method list had no "stop" (it should be listed, and selected when listed).

## Logs

[logs/2026-11-29-11-12-43/](logs/2026-11-29-11-12-43/) (`MANIFEST.txt`). The live `Papyrus.0.log` rotated at 11:08
(new game session), so the bug session is in [Papyrus.1.log](logs/2026-11-29-11-12-43/Papyrus.1.log).
`Papyrus.0.log` and `Injury_Engine.log` are the newer session and were not reviewed.

## Findings

- [Papyrus.1.log:1722](logs/2026-11-29-11-12-43/Papyrus.1.log#L1722), 1724, 1753 (Nia torturing) and
  [3195](logs/2026-11-29-11-12-43/Papyrus.1.log#L3195), 3197 (Coralyn torturing):
  `TortureStatus: ... -> ...|Torturer|<torturer>|<victim>|punch`. The role came back as **`Torturer`** and methods as
  `!Fire,!Frost,!Shock`: Papyrus interns strings case-insensitively, so another literal decided the spelling.
- The panel compared `st.role === 'torturer'`, so it never saw the running torture. `queryTarget` fell back to
  `choosePlainPair` (the menu's actor became the *tortured*, another NPC the torturer) and `applyTorturerStatus` never
  added "stop". Both reported symptoms come from this one bug.
- The begin side worked: `BeginTorture: Nia -> Coralyn punching strikes:0` (line 1400), `Bob: Coralyn -> Nia` (3017).

## Results

| Part | Change |
|---|---|
| [injury_engine_torture.js](../../PrismaUI/views/SkyrimNet_SexLab/panels/injury_engine_torture.js) | `parseStatus` lowercases the role, each method and the running method; header comment notes it. |
| KNOWLEDGEBASE | Papyrus string-interning entry: short literals do flip case (`Torturer`, `Fire`), so consumers must compare case-insensitively. |
| CHANGELOG / CHANGELOG-player | One fix line each. |

No DLL, Papyrus or ESP change. Node is not installed, so the JS had no syntax check (reviewed by eye).

Unchanged on purpose: with **no** running torture, the menu's actor is still the default *tortured* (documented
design). If the user wants the target as the default torturer there too, change `choosePlainPair` / `onOpen`.

## Not yet tested (risks)

1. The panel fix (reopen the TargetMenu; reload if PrismaUI caches the view).
2. Everything still open from checkpoint 18: Precision pitch, landed missed swings, the part graph spill, Precision
   body parts, `External_Torture` named-part spill.

## Next

1. In game: start Nia → Coralyn punch (12+). TargetMenu on Nia → Torture: torturer Nia, method **stop** selected,
   button Stop. On Coralyn: torturer Nia, stop selected. Switch the torturer pulldown to someone idle: no stop; back to
   Nia: stop again. Greyed fire / frost / shock read "(needs Flames)" etc. Stop works.
2. Checkpoint 18's Next list (verbose logging on, Precision installed): `pitch -> `, `swing N missed ... landing`,
   `spill ...`, `precision hit ... -> part ...`, a run without Precision.
3. Bring `Injury_Engine.log` + `Papyrus.0.log`.
4. Resume from `20-checkpoint.md`.
