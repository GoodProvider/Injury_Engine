# Torture panel checkpoint 02 (2026-11-28)

Repo `Injury_Engine` · branch `main` · baseline `0a1fdcd` · nothing committed. The checkpoint-01 work (panel, running
tortures, ESP records) and the review-02 work are still uncommitted in the same tree. This session builds on top.

## Goal

Offer only the torture methods that an attack or other animation can carry. While a torture runs, the torturer
really attacks: a whip swing, a spell cast, or a physical attack.

## Decisions

- **Every source is kept.** pinching, slapping and pulling stay as injury sources, because SkyrimNet_SexLab,
  `External_Torture`, `Main.Torture` and the Diary of Mine classification still use them. They are only removed from
  what this mod offers: `Torture_Target`, `TortureBegins`, the decorators and the panel.
- **Slap is offered only with Diary of Mine.** Its `DOMSlap` weapon (DiaryOfMine.esm 0x404724) is equipped and swung,
  and `slapping.json` already classifies that hit as slapping torture. Diary of Mine's own slap animations are FNIS
  idles (`DoMSta_slap_forward` and others). They are not used, because the weapon swing gives a real hit.
- **Pinch and pull** have no animation, so they are not offered. A request for them falls back to the first usable
  method (punch at the latest). A saved slot running pinch or pull switches method in `Validate`.
- **Real hits (user decision).** Slap and punch send `attackStart` only, and the DLL turns the real hit into torture.
  There is no scripted hit, since it would count twice. A miss lands nothing. Spells: the Torture spell is equipped in
  the right hand, then `BeginCastRight`, then `InterruptCast` after 1.2 s. The whip is unchanged: a swing plus
  `Main.Lash`, with the ENCH hit ignored through `in_action`.

## Results (built, not tested in game)

| Part | Change |
|---|---|
| [Injury_Engine_Actions.psc](../../Scripts/Source/Injury_Engine_Actions.psc) | New `ArmTorture` / `EnsureArmed` / `StrikeOnce` / `DisarmTorture` / `StrikeReach` (whip 120, slap / punch 70, spells 250). `SlapWeapon`, `IsAnimated`. Method lists are `whip,slap,punch,fire,frost,shock`, with `!slap` without Diary of Mine. The hands are saved in `injury_engine.arm_*` plus the list `armed_actors`; `lent_weapon` records a whip or DOMSlap lend. `ReturnLentWhips` disarms cut-short actors on load. `TortureTarget` rewritten onto the shared code (types `whip|slap|punch`) |
| [Injury_Engine_TortureSlot.psc](../../Scripts/Source/Injury_Engine_TortureSlot.psc) | `Begin` → `ArmTorture`, `Tick` → `StrikeReach` + `StrikeOnce`, `Finish` → `DisarmTorture`. Removed `ArmWhip`, `DisarmWhip`, `cast_spell`, `previous_weapon` and `REACH`. `Validate` switches pinch / pull slots |
| [TortureMethods.cpp](../../SKSE_Source/src/TortureMethods.cpp) | `kMethods` = whip, slap, punch, fire, frost, shock. `HandBits()`: punch always, slap when DOMSlap resolves |
| YAML / panel | `TortureBegins.yaml` description; panel JS `BASE_METHODS`, default `punch`, slap note "needs Diary of Mine"; option JSON description |
| Docs | CLAUDE.md (Flow), README, `docs/authors/actions.md`, `docs/developers/papyrus.md` (keys), CHANGELOG.md, CHANGELOG-player.md, KNOWLEDGEBASE (running tortures entry) |
| Build | The `compile: papyrus` command reported no errors. `make dll` exit 0, and the DLL is in `SKSE/Plugins/Injury_Engine.dll`. No ESP change |

Logs: [logs/2026-11-28-08-10-28/](logs/2026-11-28-08-10-28/) holds a manifest only. Nothing was run in game.

## Not yet tested (risks, each with a fallback)

1. An out-of-combat NPC's `attackStart` lands a real hit on the victim at 70 units, and `Injury_Engine.log` shows
   `classify ... punching` / `slapping`. Fallback: lower the reach, or add a scripted hit plus a DLL suppression flag.
2. `BeginCastRight` makes an NPC fire its equipped concentration spell, with `classify ... fire` ticks. Fallback: keep
   the animation and add `spell.Cast(torturer, victim)` inside `StrikeOnce`'s window.
3. NPCs re-equipping their own weapon between strikes. `EnsureArmed` runs before every strike; watch for a punch that
   lands as real `bludgeoning`.
4. The DOMSlap lend and return, and the weapons and spells coming back on Stop and after a load.
5. The checkpoint-01 risks still stand: the panel JS loading, `PathToReference` with the override lifted, the ESL
   faction EditorIDs in `is_in_faction`, and save / load mid-torture.

## Next

1. Launch Skyrim with SkyrimNet_SexLab (and Diary of Mine if you want slap) and turn on verbose logging.
2. TargetMenu on NPC A → **Torture**, torturer NPC B, method **punch**, Start. Expected: B empties their hands, walks
   close and punches every 2 s, with no combat. Then press Stop: B's weapon comes back.
3. Repeat with **slap** (DOMSlap is lent and taken back), **fire** (on an NPC who knows Flames: a cast animation and
   burning ticks) and **whip** (unchanged).
4. Check the method pulldown: there is no pinch or pull, and slap is greyed out without Diary of Mine. Then use
   SkyrimNet webUI → Refresh Actions and check that `Torture_Target` offers `whip|slap|punch`.
5. Save and load mid-torture, then load a save taken mid-`Torture_Target`: the weapons should come back.
6. Bring `Papyrus.0.log`, `Injury_Engine.log`, `Magelight.log` and the SkyrimNet logs. Resume from
   `checkpoints/2026-11-27-torture-panel/03-checkpoint.md`.
