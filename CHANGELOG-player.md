## Unreleased

### Body parts
- When a body part can take no more, the rest of the attack moves to the nearest part (a full right arm spills to the body, then to the right leg before the left side), instead of a random one.
- With Precision, a hit wounds the body part it actually struck (people, humanoid beast forms, trolls, and the head, body and hind legs of wolves and dogs; other creatures still pick at random).
- With Precision and Accurate Projectile Collision, arrows and spells also wound the body part they struck.
- Fix: pausing the game during a Torture spell no longer scatters its last hits over random body parts.
- With sexual parts on, a full body spills to the nipples, privates or ass first, and a full face to the lips, before other body parts.

### Torture
- With Precision, the torturer now aims swings down at a cowering victim, and a punch or slap that keeps missing still lands (this also fixes torture between followers under Precision).
- When the whip keeps missing, the torturer steps in closer; the torturer also stands a little closer from the start, and aims lower at a victim who is crouching or covering up.
- The victim cowers at first, and once the torture has taken them halfway to collapse they try to cover themselves instead (needs Diary of Mine).
- Fix: a torture now ends when the victim collapses, and the victim stays down instead of getting up to cower again.
- NPCs can now torture someone until it is stopped: the LLM can start it (the speaker tortures someone, or gets tortured) and stop it (the torturer stops, or the victim's torturer relents).
- With SkyrimNet_SexLab, its target menu hotkey has a new **Torture** option: choose who gives the order, the torturer, the method and the victim. On someone already torturing or being tortured, it offers **stop**.
- Fix: opening the Torture option on someone already torturing now makes them the torturer and selects **stop**.
- In the Torture option, someone being tortured is shown greyed out as a torturer, and someone torturing is shown greyed out as a victim, instead of offering a start that is then refused.
- Fire, frost and shock torture can be used by NPCs who know Flames, Frostbite or Sparks.
- New setting "Torture time limit (seconds)" (default 180).
- NPCs are only offered torture methods they can actually use; in the torture panel the others are greyed out (the whip without a padded whip, fire / frost / shock without the spell).
- The torturer really attacks: whip swings, slaps with Diary of Mine's slap, punches, or casts the torture spell. Pinching and hair pulling have no attack animation, so NPCs no longer choose them (other mods can still use them). Slapping needs Diary of Mine. The torturer's own weapons and spells come back when the torture ends.
- "NPC must already carry a whip" is now off by default (an earlier saved setting is kept).
- Fix: more than one torture can run at the same time.
- Fix: a torturer standing too far from the victim no longer just puts the whip away and wanders off; they walk over first.
- The torturer draws the weapon at once, keeps it out for the whole torture, and strikes again and again without pauses until the torture is stopped.
- A torturer who gets stuck on the way to the victim is moved next to them.
- Fix: fire, frost and shock torture now work: the torturer holds the spell until out of magicka, then waits until it is half full again.
- Fix: whip strikes now land when the swing actually hits, instead of the hit being heard and narrated with no visible swing.
- Fix: no extra strike lands after the torture is stopped.
- Fix: the torturer walks straight to the victim instead of circling around them.
- Fix: when a hit pushes the victim back, the torturer steps forward and keeps hitting instead of swinging at the air.
- The tortured person now stands still and cowers until the torture stops or they collapse, instead of walking away.
- Fix: punches ordered by the LLM (Torture_Target) now actually swing and land.
- Fix: a Diary of Mine slave who isn't allowed to hold weapons no longer equips and unequips the whip over and over. Such a slave punches (or uses a torture spell they know) instead; whip and slap are greyed out for them in the torture panel.
- Fix: fire, frost and shock torture now actually burn, freeze and shock the victim.
- Fix: the torturer stands still while hitting and takes a short straight step forward when the victim gets out of reach, instead of walking in a half circle.
- Fix: fire, frost and shock hit the victim in the chest instead of going past them.
- The torture menu opened without a target shows the torture that is running.
- Fix: a punch no longer ends the torture by starting a short fight.
- New settings "Torture begins" and "Torture ends": a narration (or event, or nothing) when a torture starts and when it is stopped or time runs out.
- The torture panel keeps the running torturer and victim selected, and never picks you as the victim by default.
- The torture action now asks for a few hits or many: a few hits is a short punishment that ends by itself (new setting "Strikes in a short torture", default 3, replaces "Maximum lashes per action"), many goes on until stopped. The separate short torture action is gone.
- The torture action now asks for 3 hits, 9 hits or many (until stopped); "Strikes in a short torture" is only used by older prompts. The SexLab torture panel has a new **hits** choice: 3, 9 or 12+ (until stopped).
- With Injury Engine loaded, SkyrimNet_SexLab's "Whip" actions are no longer offered; NPCs use Injury Engine's torture instead.
- The victim cowers while being tortured. A victim who collapses from the torture ends it and stays down; the collapse is narrated. A collapsed victim can't be tortured again until back on their feet.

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
