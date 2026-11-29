# 2026-11-29 crash: checkpoint 01

## Diagnosis

Logs are in `logs/`. The setup is SE 1.5.97 with Requiem and .NET Script Framework (NSF).

- `Crash_2026_11_27_18-25-55.txt` is **not Injury Engine**. Injury_Engine.dll and Injury_Engine.esp were not loaded in that session. It is a vanilla `Hit` dialogue crash (SkyrimSE+56CCB0) from a Requiem lightning spell.
- `Crash_2026_11_27_14-13-44.txt` **is Injury Engine 0.2.3**. NSF threw `Trying to invoke missing hook (0x7FFBCD034B04)`.
  - Injury_Engine.dll was loaded at base 0x7FFBCCFF0000, so the address is RVA 0x44B04.
  - In the 0.2.3 DLL (`versions/Injury_Engine 0.2.3.7z`, dumpbin), that RVA is the return address right after `call [ProcessHitData::func]`.
  - Cause: an NSF hook already sat on the call site SE 37673+0x3C0. Our `write_call` saved NSF's stub as "the original". NSF finds its hook by the return address, which was ours, so the lookup failed and NSF threw.

## Fix (done, DLL built and deployed 14:06)

- `SKSE_Source/src/Hooks.cpp`: new `CallSiteChainable` (and `ReadableCode`). It runs before the `ProcessHitData` and `GetFactionFightReaction` `write_call`s:
  - It follows the existing call through `FF 25` / `E9` jumps.
  - If the call ends in the game or in another DLL, the hook is installed and chained. A foreign DLL is logged at info.
  - If it ends in anonymous code or a NetScriptFramework module, the hook is skipped with a warning, and the existing fallbacks apply.
- Docs updated: CHANGELOG.md, CHANGELOG-player.md, CLAUDE.md (two hook clauses), KNOWLEDGEBASE.md.

## Test

1. Start the game on the dev setup. `Injury_Engine.log` must still show `ProcessHitData hook installed` and `GetFactionFightReaction hook installed`, with no "skipped" warning.
2. Check that torture still works: a torture punch takes no health, and a padded whip lash starts no fight.
3. Send the reporting user the new DLL. Their `Injury_Engine.log` should show `... hook skipped: call site ... already hooked by ...`, and melee combat should no longer crash.

## Open

- Not committed yet.
- Which NSF plugin owns the hook is unknown. The skip warning in the user's log will name the module, or say "code outside any module".
