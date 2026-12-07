# Test: trasparenza delle animazioni (scheda Effects) - tutte le skill dei due menu

Generato il 07/12/2026 da skill_elenco.inc / skill_terra.inc (383 skill). Ogni skill ha una lettera: il tipo dice
quale meccanismo del client la disegna. Se un tipo funziona per 2-3 skill, quasi sempre funziona per tutte quelle
del tipo; le skill da provare per prime sono in **Prima prova**.

## Come provare
Prepara: personaggio A (tu) e personaggio B (un altro account, nello stesso party se serve), mostri vicini.
Per ogni skill: mettila in tabella al **20%**, poi al **0%** (solo Skill animations), poi toglila.
- **A - Su di se'** (buff, aure): con "On my character" acceso la lancia A -> trasparente su A; la lancia B (su se
  stesso) -> piena, a meno che "On others" sia acceso.
- **B - Su un altro giocatore** (Blessing, Heal...): A la lancia su B -> su B conta "On others"; B su A -> "On my
  character".
- **C - Attacco a un bersaglio**: A su un mostro -> "On my character" (la mia skill su un mostro e' mia); B su un
  mostro -> "On others"; un mostro su A -> "On my character".
- **D - A terra senza area** (Storm Gust, Lord of Vermilion, Meteor Storm, Arrow Shower...): A la lancia su un
  gruppo di mostri -> "On my character"; B -> "On others". Guardare: cerchio del lancio (resta sempre normale),
  animazione grande, colpi sui mostri.
- **E - Area a terra** (sezione **Ground skills**, minimo 10%): l'area messa da A -> "Placed by me"; da B ->
  "Placed by others". Anche l'animazione del lancio, se la skill e' pure in Skill animations.
Per tutte: niente parti **nere** o scure, niente sfarfallii, l'effetto non sbiadisce piu' del valore scelto col
tempo (aree e aure che durano), FPS uguali. Se qualcosa non va: `projectnt_dll.log` (righe "opacita': ...").

## Prima prova (un esempio per meccanismo)
- [ ] A Magnificat, Angelus (strati .str opachi), Energy Coat, Two-Hand Quicken
- [ ] B Blessing, Heal, Increase AGI, Kyrie Eleison, Providence (angelo)
- [ ] C Asura Strike, Bowling Bash, Cold Bolt, Holy Light, Sonic Blow
- [ ] D Storm Gust, Lord of Vermilion, Meteor Storm, Heaven's Drive, Arrow Shower
- [ ] E Pneuma, Safety Wall, Magnus Exorcismus, Land Protector, Sanctuary, Volcano, una canzone (Bragi), Gospel

## Dopo il controllo generale (07/12/2026, commit f3bed58dc): i casi nuovi
- [x] **Aure gia' attive**: restano intere quando un personaggio entra nella visuale (voluto: dicono che buff ha).
- [ ] **Ice Wall** (effetto dentro un altro effetto): al 20% tutto il muro trasparente, niente pezzi pieni.
- [ ] **Colpi con danno** (pacchetto 0x1de): Jupitel Thunder, Soul Strike, Napalm Beat, Holy Light, Bowling Bash al
  20%, su un mostro: anche gli schizzi e le scintille trasparenti.
- [ ] **Supporto** (pacchetto 0x9cb): Heal, Cure, Gloria, Impositio Manus, Suffragium, Aspersio al 20%.
- [ ] **Aree particolari**: Quagmire, Fire Wall, Ganbantein, Land Protector, Deluge/Volcano/Violent Gale, una canzone
  e una danza, Gospel.
- [ ] **Trappole**: Ankle Snare e Claymore Trap in Skill animations al 20%: la trappola a terra resta **normale**
  (anche il lancio si puo' vedere trasparente).
- [ ] **Sempre normali**: i numeri dei danni, il cerchio del lancio, l'aura del livello 99, gli oggetti a terra.
- [ ] Ripasso: Angelus/Providence senza parti nere, Storm Gust, LoV, Meteor, Pneuma, Safety Wall; FPS uguali con
  tante skill in giro.

## Senza finestra di tempo (07/12/2026)
- [ ] **Il bug**: Increase AGI al 10% su di te, subito una Red Potion: la cura della pozione deve essere **normale**.
  Lo stesso con un mostro che ti colpisce subito dopo una skill della tabella: colpi normali.
- [ ] **Ice Wall solo in Ground skills** al 20%: anche i cristalli che spariscono subito trasparenti.
- [ ] **Colpi in ritardo**: Storm Gust, Jupitel Thunder, Lord of Vermilion, Meteor Storm, Heaven's Drive al 20% su
  un gruppo di mostri: guardare anche i colpi sui mostri, non solo l'animazione grande. Se restano pieni, dirlo.
- [ ] Ripasso veloce: Blessing / Magnificat / Angelus / Providence (A, B), Bowling Bash / Holy Light (C), Pneuma /
  Safety Wall / Sanctuary (E), trappole normali.

## Tutte le skill, per mestiere
(A = su di se', B = su un altro, C = attacco, D = a terra senza area, E = area a terra / Ground skills,
le trappole restano sempre normali)

### Novice

- [ ] A First Aid (142)
- [ ] A Play Dead (143)
- [ ] E Come to me, honey~ (410)

### Swordman

- [ ] A Auto Berserk (146)
- [ ] A Endure (8)
- [ ] A Magnum Break (7)
- [ ] C Bash (5)
- [ ] C Provoke (6)

### Mage

- [ ] A Energy Coat (157)
- [ ] A Sight (10)
- [ ] C Cold Bolt (14)
- [ ] C Fire Ball (17)
- [ ] C Fire Bolt (19)
- [ ] C Frost Diver (15)
- [ ] C Lightning Bolt (20)
- [ ] C Napalm Beat (11)
- [ ] C Soul Strike (13)
- [ ] C Stone Curse (16)
- [ ] D Thunder Storm (21)
- [ ] E Fire Wall (18)
- [ ] E Safety Wall (12)

### Archer

- [ ] A Arrow Crafting (147)
- [ ] A Improve Concentration (45)
- [ ] C Charge Arrow (148)
- [ ] C Double Strafe (46)
- [ ] D Arrow Shower (47)

### Acolyte

- [ ] A Angelus (33)
- [ ] A Aqua Benedicta (31)
- [ ] A Ruwach (24)
- [ ] A Signum Crucis (32)
- [ ] A Teleport (26)
- [ ] B Blessing (34)
- [ ] B Cure (35)
- [ ] B Heal (28)
- [ ] B Increase Agility (29)
- [ ] C Decrease Agility (30)
- [ ] C Holy Light (156)
- [ ] E Pneuma (25)
- [ ] E Warp Portal (27)

### Merchant

- [ ] A Buying Store (2535)
- [ ] A Change Cart (154)
- [ ] A Change Cart 2 (2544)
- [ ] A Crazy Uproar (155)
- [ ] A Item Appraisal (40)
- [ ] A Vending (41)
- [ ] C Cart Revolution (153)
- [ ] C Mammonite (42)

### Thief

- [ ] A Back Slide (150)
- [ ] A Hiding (51)
- [ ] A Pick Stone (151)
- [ ] B Detoxify (53)
- [ ] C Envenom (52)
- [ ] C Sprinkle Sand (149)
- [ ] C Steal (50)
- [ ] C Throw Stone (152)

### Knight

- [ ] A Auto Counter (61)
- [ ] A One-Hand Quicken (495)
- [ ] A Two-Hand Quicken (60)
- [ ] C Bowling Bash (62)
- [ ] C Brandish Spear (57)
- [ ] C Charge Attack (1001)
- [ ] C Pierce (56)
- [ ] C Spear Boomerang (59)
- [ ] C Spear Stab (58)

### Priest

- [ ] A Gloria (75)
- [ ] A Magnificat (74)
- [ ] A Redemptio (1014)
- [ ] B Aspersio (68)
- [ ] B Impositio Manus (66)
- [ ] B Kyrie Eleison (73)
- [ ] B Resurrection (54)
- [ ] B Slow Poison (71)
- [ ] B Status Recovery (72)
- [ ] B Suffragium (67)
- [ ] C Lex Aeterna (78)
- [ ] C Lex Divina (76)
- [ ] C Turn Undead (77)
- [ ] D B.S Sacramenti (69)
- [ ] E Magnus Exorcismus (79)
- [ ] E Sanctuary (70)

### Wizard

- [ ] A Frost Nova (88)
- [ ] A Sight Blaster (1006)
- [ ] A Sightrasher (81)
- [ ] C Earth Spike (90)
- [ ] C Jupitel Thunder (84)
- [ ] C Sense (93)
- [ ] C Water Ball (86)
- [ ] D Fire Pillar (80)
- [ ] D Heaven's Drive (91)
- [ ] D Lord of Vermilion (85)
- [ ] D Meteor Storm (83)
- [ ] D Storm Gust (89)
- [ ] E Ice Wall (87)
- [ ] E Quagmire (92)

### Blacksmith

- [ ] A Adrenaline Rush (111)
- [ ] A Full Adrenaline Rush (459)
- [ ] A Greed (1013)
- [ ] A Maximize Power (114)
- [ ] A Over Thrust (113)
- [ ] A Weapon Perfection (112)
- [ ] B Repair Weapon (108)
- [ ] D Hammer Fall (110)

### Hunter

- [ ] A Remove Trap (124) (solo il lancio: le trappole non cambiano mai)
- [ ] C Spring Trap (131) (solo il lancio: le trappole non cambiano mai)
- [ ] C Beast Strafing (499)
- [ ] C Blitz Beat (129)
- [ ] C Phantasmic Arrow (1009)
- [ ] D Ankle Snare (117)
- [ ] D Blast Mine (122)
- [ ] D Claymore Trap (123) (trappola: deve restare sempre normale)
- [ ] D Detect (130)
- [ ] D Flasher (120)
- [ ] D Freezing Trap (121) (trappola: deve restare sempre normale)
- [ ] D Land Mine (116)
- [ ] D Sandman (119)
- [ ] D Shockwave Trap (118) (trappola: deve restare sempre normale)
- [ ] D Skid Trap (115) (trappola: deve restare sempre normale)
- [ ] D Talkie Box (125)

### Assassin

- [ ] A Cloaking (135)
- [ ] A Poison React (139)
- [ ] B Enchant Poison (138)
- [ ] C Grimtooth (137)
- [ ] C Sonic Blow (136)
- [ ] C Throw Venom Knife (1004)
- [ ] C Venom Splasher (141)
- [ ] E Venom Dust (140)

### Crusader

- [ ] A Auto Guard (249)
- [ ] A Defender (257)
- [ ] A Grand Cross (254)
- [ ] A Reflect Shield (252)
- [ ] A Shrink (1002)
- [ ] A Spear Quicken (258)
- [ ] B Devotion (255)
- [ ] B Providence (256)
- [ ] C Holy Cross (253)
- [ ] C Shield Boomerang (251)
- [ ] C Shield Charge (250)

### Monk

- [ ] A Blade Stop (269)
- [ ] A Call Spirits (261)
- [ ] A Chain Combo (272)
- [ ] A Combo Finish (273)
- [ ] A Combo Repeat (4901)
- [ ] A Combo Save (4902)
- [ ] A Critical Explosion (270)
- [ ] A Relocation Target Attack (4903)
- [ ] A Steel Body (268)
- [ ] B Absorb Spirits (262)
- [ ] B Ki Translation (1015)
- [ ] C Asura Strike (271)
- [ ] C Finger Offensive (267)
- [ ] C Investigate (266)
- [ ] C Ki Explosion (1016)
- [ ] D Body Relocation (264)

### Sage

- [ ] A Abracadabra (290)
- [ ] A Auto Spell (279)
- [ ] A Cast Cancel (275)
- [ ] A Create Elemental Converter (1007)
- [ ] A Magic Rod (276)
- [ ] B Flame Launcher (280)
- [ ] B Frost Weapon (281)
- [ ] B Lightning Loader (282)
- [ ] B Seismic Weapon (283)
- [ ] C Dispell (289)
- [ ] C Elemental Change (Earth) (1017)
- [ ] C Elemental Change (Fire) (1018)
- [ ] C Elemental Change (Water) (1008)
- [ ] C Elemental Change (Wind) (1019)
- [ ] C Spell Breaker (277)
- [ ] E Deluge (286)
- [ ] E Land Protector (288)
- [ ] E Violent Gale (287)
- [ ] E Volcano (285)

### Rogue

- [ ] A Raid (214)
- [ ] C Back Stab (212)
- [ ] C Close Confine (1005)
- [ ] C Intimidate (219)
- [ ] C Steal Coin (211)
- [ ] C Strip Armor (217)
- [ ] C Strip Helm (218)
- [ ] C Strip Shield (216)
- [ ] C Strip Weapon (215)
- [ ] D Cleaner (222)
- [ ] D Flag Graffiti (221)
- [ ] E Graffiti (220)

### Alchemist

- [ ] A Call Homunculus (243)
- [ ] A Pharmacy (228)
- [ ] A Rest (244)
- [ ] A Resurrect Homunculus (247)
- [ ] A Twilight Alchemy (496)
- [ ] A Twilight Alchemy (497)
- [ ] A Twilight Alchemy (498)
- [ ] B Berserk Pitcher (446)
- [ ] B Chemical Protection Armor (236)
- [ ] B Chemical Protection Helm (237)
- [ ] B Chemical Protection Shield (235)
- [ ] B Chemical Protection Weapon (234)
- [ ] B Potion Pitcher (231)
- [ ] C Acid Terror (230)
- [ ] D Bio Cannibalize (232)
- [ ] D Sphere Mine (233)
- [ ] E Demonstration (229)

### Bard

- [ ] A Adaptation to Circumstances (304)
- [ ] A Encore (305)
- [ ] A Unbarring Octave (318)
- [ ] C Musical Strike (316)
- [ ] C Pang Voice (1010)
- [ ] E A Drum on the Battlefield (309)
- [ ] E Assassin Cross of Sunset (320)
- [ ] E Dissonance (317)
- [ ] E Eternal Chaos (308)
- [ ] E Into the Abyss (312)
- [ ] E Invulnerable Siegfried (313)
- [ ] E Loki's Veil (311)
- [ ] E Lullaby (306)
- [ ] E Mr. Kim A Rich Man (307)
- [ ] E Poem of Bragi (321)
- [ ] E The Apple of Idun (322)
- [ ] E The Ring of Nibelungen (310)
- [ ] E Whistle (319)

### Dancer

- [ ] A Scream (326)
- [ ] C Throw Arrow (324)
- [ ] C Wink of Charm (1011)
- [ ] E Fortune's Kiss (329)
- [ ] E Humming (327)
- [ ] E Please Don't Forget Me (328)
- [ ] E Service for You (330)
- [ ] E Ugly Dance (325)

### Gunslinger

- [ ] A Adjustment (505)
- [ ] A Desperado (516)
- [ ] A Flip the Coin (500)
- [ ] A Gatling Fever (517)
- [ ] A Increasing Accuracy (506)
- [ ] A Madness Canceller (504)
- [ ] C Bull's Eye (503)
- [ ] C Cracker (508)
- [ ] C Disarm (513)
- [ ] C Dust (518)
- [ ] C Fling (501)
- [ ] C Full Buster (519)
- [ ] C Magical Bullet (507)
- [ ] C Piercing Shot (514)
- [ ] C Rapid Shower (515)
- [ ] C Spread Attack (520)
- [ ] C Tracking (512)
- [ ] C Triple Action (502)
- [ ] E Ground Drift (521)

### Ninja

- [ ] A Cicada Skin Shed (531)
- [ ] A Lightning Jolt (541)
- [ ] A Mirror Image (532)
- [ ] A Ninja Aura (543)
- [ ] A Snow Flake Draft (539)
- [ ] C Exploding Dragon (536)
- [ ] C First Wind (542)
- [ ] C Flaming Petals (534)
- [ ] C Freezing Spear (537)
- [ ] C Haze Slasher (528)
- [ ] C Killing Strike (544)
- [ ] C Shadow Slash (530)
- [ ] C Throw Fuuma Shuriken (525)
- [ ] C Throw Kunai (524)
- [ ] C Throw Shuriken (523)
- [ ] C Throw Zeny (526)
- [ ] C Wind Blade (540)
- [ ] D Shadow Jump (529)
- [ ] E Blaze Shield (535)
- [ ] E Flip Tatami (527)
- [ ] E Watery Evasion (538)

### Lord_Knight

- [ ] A Aura Blade (355)
- [ ] A Berserk (359)
- [ ] A Concentration (357)
- [ ] A Parry (356)
- [ ] A Tension Relax (358)
- [ ] C Head Crush (398)
- [ ] C Joint Beat (399)
- [ ] C Spiral Pierce (397)

### High_Priest

- [ ] B Assumptio (361)
- [ ] E Basilica (362)

### High_Wizard

- [ ] A Amplify Magic Power (366)
- [ ] C Magic Crasher (365)
- [ ] C Napalm Vulcan (400)
- [ ] D Ganbantein (483)
- [ ] E Gravitation Field (484)

### Whitesmith

- [ ] A Axe Tornado (2280)
- [ ] A Cart Boost (387)
- [ ] A Maximum Over Thrust (486)
- [ ] A Melt Down (384)
- [ ] A Weapon Refine (477)
- [ ] C Axe Boomerang (2278)
- [ ] C Cart Termination (485)

### Sniper

- [ ] A True Sight (380)
- [ ] A Wind Walk (383)
- [ ] C Falcon Assault (381)
- [ ] C Sharp Shooting (382)

### Assassin_Cross

- [ ] A Create Deadly Poison (407)
- [ ] A Enchant Deadly Poison (378)
- [ ] A Meteor Assault (406)
- [ ] C Soul Destroyer (379)

### Paladin

- [ ] A Sacrifice (368)
- [ ] C Pressure (367)
- [ ] C Shield Chain (480)
- [ ] E Gospel (369)

### Champion

- [ ] A Chain Crush Combo (372)
- [ ] A Dangerous Soul Collect (401)
- [ ] A Tiger Knuckle Fist (371)
- [ ] C Palm Push Strike (370)

### Professor

- [ ] A Double Casting (482)
- [ ] A Health Conversion (373)
- [ ] A Memorize (403)
- [ ] C Mind Breaker (402)
- [ ] C Soul Burn (375)
- [ ] C Soul Change (374)
- [ ] E Spider Web (405)
- [ ] E Wall of Fog (404)

### Stalker

- [ ] A Chase Walk (389)
- [ ] A Preserve (475)
- [ ] A Reject Sword (390)
- [ ] C Full Strip (476)

### Creator

- [ ] B Full Chemical Protection (479)
- [ ] C Acid Demonstration (490)
- [ ] D Plant Cultivation (491)
- [ ] D Slim Potion Pitcher (478)

### Clown

- [ ] A Longing for Freedom (487)
- [ ] B Marionette Control (396)
- [ ] C Arrow Vulcan (394)
- [ ] C Tarot Card of Fate (489)
- [ ] E Moonlit Water Mill (395)
- [ ] E Wand of Hermode (488)

### Baby

- [ ] A Mom, Dad, I love you! (408)
- [ ] E Mom, Dad, I miss you! (409)

### Taekwon

- [ ] A Break Fall (420)
- [ ] A Counter Kick (419)
- [ ] A Counter Kick Stance (418)
- [ ] A Heel Drop (415)
- [ ] A Heel Drop Stance (414)
- [ ] A High Jump (426)
- [ ] A Roundhouse Kick (417)
- [ ] A Roundhouse Stance (416)
- [ ] A Running (411)
- [ ] A TaeKwon Mission (493)
- [ ] A Tornado Kick (413)
- [ ] A Tornado Stance (412)
- [ ] A Warm Wind (425)
- [ ] C Flying Side Kick (421)

### Star_Gladiator

- [ ] A Comfort of the Moon (432)
- [ ] A Comfort of the Stars (433)
- [ ] A Comfort of the Sun (431)
- [ ] A Feeling (427)
- [ ] A Union (444)
- [ ] A Warmth of the Moon (429)
- [ ] A Warmth of the Stars (430)
- [ ] A Warmth of the Sun (428)
- [ ] C Hatred (434)

### Soul_Linker

- [ ] B Alchemist Spirit (445)
- [ ] B Assassin Spirit (457)
- [ ] B Bard and Dancer Spirits (455)
- [ ] B Blacksmith Spirit (458)
- [ ] B Crusader Spirit (450)
- [ ] B Hunter Spirit (460)
- [ ] B Kaahi (463)
- [ ] B Kaite (465)
- [ ] B Kaizel (462)
- [ ] B Kaupe (464)
- [ ] B Knight Spirit (452)
- [ ] B Monk Spirit (447)
- [ ] B Priest Spirit (454)
- [ ] B Rebirth Spirit (494)
- [ ] B Rogue Spirit (456)
- [ ] B Sage Spirit (449)
- [ ] B Soul Linker Spirit (461)
- [ ] B Star Gladiator Spirit (448)
- [ ] B Super Novice Spirit (451)
- [ ] B Wizard Spirit (453)
- [ ] C Eska (472)
- [ ] C Eske (471)
- [ ] C Esma (469)
- [ ] C Estin (467)
- [ ] C Estun (468)
- [ ] C Eswoo (470)

### ?

- [ ] A Alchemy (392)
- [ ] A Create Coin (385)
- [ ] A Create Nugget (386)
- [ ] A Synthesis Potion (393)
- [ ] D Auto Attack System (388)
