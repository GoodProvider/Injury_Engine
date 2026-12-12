## 0.3.1

### Torture
- Fix: the whip stopped after one lash, or swung over a ducking victim.
- Fix: after a torture was stopped, the torturer could stab the victim with their own weapon.
- Fix: torture whip swings that grazed a bystander wounded them.
- Bards and NPCs in scenes stop their scene while they torture or are tortured.
- A torturer who never lands a strike gives up (new setting, 15 seconds).
- Fix: switching the method no longer strikes the old victim or moves to another actor.
- Fix: Diary of Mine captured slaves can be tortured again.
- Torture option: greyed-out methods say why; Allow / Disallow weapons for Diary of Mine slaves.
- With SkyrimNet_DOM, the first torture line says why the victim is being punished.

### Wounds / healing
- Torture wounds heal faster with natural regeneration (new defaults).
- Fix: SkyrimNet_SexLab's "torture sexual parts" switch now stays on.
- The overlay bar shows real damage as a red segment.

## 0.3.0

### Torture
- NPCs can torture someone for 3 hits, 9 hits or until stopped; the LLM starts and stops it.
- The torturer really attacks: whip swings, punches, Diary of Mine slaps, or a held torture spell.
- Fire, frost and shock torture for NPCs who know Flames, Frostbite or Sparks.
- NPCs are only offered methods they can use; pinching and hair pulling are no longer chosen.
- The torturer walks over (or is moved if stuck), keeps the weapon out and strikes without pauses.
- When the victim is pushed back or swings miss, the torturer steps in closer instead of hitting air.
- The victim holds still and cowers, then covers up past halfway to collapse (with Diary of Mine).
- A torture ends when the victim collapses, and the victim stays down instead of getting up.
- A Diary of Mine slave who may not hold weapons punches instead of fighting DOM over the whip.
- With SkyrimNet_SexLab, its target menu has a **Torture** option: torturer, method, hits, victim.
- In the Torture option, unusable methods and busy actors are greyed out; on a torture it offers stop.
- SkyrimNet_SexLab's "Whip" actions are not offered while Injury Engine is loaded.
- New settings "Torture begins" / "Torture ends": narration, event or nothing at start and end.
- New setting "Torture time limit (seconds)" (default 180).
- "NPC must already carry a whip" is now off by default (an earlier saved setting is kept).
- Fix: the first torture line names the body part being hit.

### Body parts
- A full body part spills to the nearest part (a full right arm to the body, then the right leg).
- With sexual parts on, a full body spills to the nipples, privates or ass first, a full face to lips.
- With Precision, a hit wounds the body part it struck (people, trolls, wolves and dogs).
- With Precision and Accurate Projectile Collision, arrows and spells wound the part they struck.

### Compatibility
- Fix: a crash during melee combat with .NET Script Framework mods (common in Requiem setups).

## 0.2.3

### Settings
- New setting "Bowels empty at death (%)": how often a person's bowels empty when killed (default 10).
- Creatures follow it: animals the same, spirits a quarter, draugr and other undead never.
- Bowels now empty less often by default (was about 4 in 10 deaths).

## 0.2.2

### Wounds
- UBE and custom vampire races get normal wound text instead of draugr text (untested in game).

## 0.2.1

### Wounds
- Bow and crossbow hits are arrow wounds, narrated as shots instead of stabs.
- Vampiric Drain and Absorb Health spells drain life instead of reading as a blow.
- Poison spells, poisoned weapons and venom have their own poison wounds.
- Vampire Lord claws read as claw wounds instead of chewing.
- Spell mods can mark spells as blood magic for their own wounds.
- Every creature has its own text for arrows, drain, poison, claws and blood magic.
- Spells no longer read as the weapon in the caster's other hand.
- A bash with a bow or crossbow is a blunt blow.

## 0.2.0

### Magelight UI
- New requirement: Magelight UI 1.7.1 or later, a separate download. Install it before updating.
- The torture overlay now runs on Magelight UI. PrismaUI is no longer needed by this mod.

### Creatures
- Creatures have their own body parts and wound text instead of reading as human wounds.
- Covered: undead, werewolves, the vampire lord, insects, animals, trolls, spriggans and dragons.
- Also covered: Durnehviir, Dwarven machines, atronachs, spirits, netch, mudcrabs, fish and birds.
- Optional sexual parts on insects, werewolves, undead and the vampire lord have their own text.

### Healing
- Werewolves and werebears feeding on a corpse get their own healing line; none at full health.
- Fortify Health and Courage are no longer read as healing.
- A health buff ending no longer leaves a made-up wound behind.

### Settings
- Removed the unused settings "Narration cooldown" and "Torture narration window".

## 0.1.6

### Combat
- Punches in combat are always real damage: mages out of magicka no longer cause torture damage.
- In combat, only the torture spells and the padded whip are torture.
- Removed the setting "Punching during combat is health not torture".
- Diary of Mine's "Slap with hand" is now slap torture in or out of combat, not a sword cut.

### Healing
- Healing costs as much as in the base game; mixed wounds on one body part heal from the worst down.
- Leftover healing is no longer taken back after the spell ends.

### SkyrimNet_DOM
- Added support for SkyrimNet_DOM 0.2.0.

## 0.1.5

### Healing
- Eating or drinking a healing item is narrated as eating or drinking, not as magic.
- NPCs with self-healing abilities no longer narrate healing every few seconds.
- One spell healing several people is narrated as a single line.

### Integration
- New mod events for torture and for the start of healing, for other mods to use.

## 0.1.4

### Wounds
- Real wounds are measured against max health and staged minor / major / severe.
- New Injury Ranges settings set where real wounds become minor, major and severe.
- Light hits below minor still count but are not narrated.
- A body part can't be hurt worse than the body has lost health.
- Death narration names the hit that actually killed.
- Killing blows in a fight are now narrated instead of only noted.

### Gear and settings
- Torture gear is renamed "Torture Padded Whip", "Torture Flames" and so on, so it sorts together.
- Narration settings are split into "Narration" (modes) and "Narration Options".

## 0.1.3

### Wounds
- Fully healed characters are described as healed, so followers stop talking about old wounds.

### Fixes
- Courage or Fortify Health refreshing or wearing off no longer gives a sudden severe wound.
- Light hits (weak weapons, burning spells) now add up to a wound, even with a health buff active.

## 0.1.2

### Fixes
- A buff wearing off (Courage, Fortify Health and the like) no longer counts as a fall or a wound.
- Walking down steps or slopes can no longer be taken for a hard landing.
- Loading a save no longer leaves old torture scenes, heal sessions or truces running.
- Loading a save during an NPC's torture action no longer stops later lashes from counting.
- Punches and weapon hits are judged by the actual swing, not by what is equipped.
- A recent whip lash no longer hides other damage that follows it.
- Torture narration no longer gets cancelled when you look away for a moment.
- Heal start narration is no longer lost while SkyrimNet is still replying.
- The overlay no longer shows an older state after quick updates.

### Fighting
- An NPC can keep several truces at once, each with its own end time.
- A late answer to an expired truce request is ignored.

### Wounds
- A mistake in an injury file now skips only that entry instead of the whole file.

## 0.1.1

### Fixes
- Fixed a game freeze when spells hit a badly tortured actor.
- Fire spells cast with empty hands no longer count as punches.
- Body parts that are switched off no longer get real wounds.

### Wounds
- Drowning now wounds the lungs.
- New setting: minimum health loss from other mods' scripts that counts as a wound.

### Narration
- Narration names attacker and victim instead of "he" / "she", so followers don't think you were hurt.
- Real hits in fights out of sight are no longer narrated (they stay short events).

### FOMOD
- FOMOD option: fight / stop / yield actions (on by default; Torture_Target always installs).
- FOMOD option: torture overlay (on by default; off sets its dashboard default to off).

## 0.1.0

### Requirements 
- Requires SkyrimNet 0.25.0, SKSE, Address Library, PapyrusUtil SE and PrismaUI.

### Pain and Healing 
- Every hit wounds a body part: swords, arrows, spells, creatures, falls and torture.
- Wounds go from light to medium to severe and heal over time, with regeneration and healing magic.
- Torture, healing, hits and killing blows are narrated, and NPCs see and feel the wounds.
- Other mods can add injury types and wound or heal body parts.

### Torture 
- Torture (whip, pinch, slap, pull, punch, fire, frost, shock) hurts but can't kill.
- Victims tortured far enough collapse until they are healed (setting).
- Craft the padded whip at the forge; "Add gear to player" also gives the three torture spells.
- Torture and lashes don't start fights.
- NPCs can torture someone with the Torture_Target action.
- A torture overlay shows a bar per tortured actor and fades out by itself.
- Optional damageable sexual body parts (setting).

### Real Damage 
- Real damage replaces torture wounds first, so a tortured victim dies only after that.

### Combat start, stop, yield
- NPCs can offer to stop a fight or yield; offers to you show a Yes / No box.
- NPCs can start a fight with Start_Fighting.
