"""Project NT: cosa il client deve sapere delle skill che abbiamo cambiato.

Usato da crea_patch_client.py, che mette i due file corretti in projectnt.grf:
- skillinfolist.lub (INFO): livello massimo, SP, portata. La portata serve al client per sapere da quanto
  lontano lanciare (senza AttackRange giusto il personaggio si avvicina troppo o da' "GetSkillAttackRange").
- skilldescript.lub (DESCRIZIONI): il testo della finestra delle skill, in inglese come il resto del client.

REGOLA: ogni volta che si cambia una skill (C++, db/import/skill_db.yml, skill_tree.yml) si aggiorna anche
qui, poi crea_patch_client.py e una patch con crea_aggiornamento.py. I valori devono coincidere con il server.

Descrizioni: si tiene l'intestazione originale (nome, livello massimo, requisiti, tipo, bersaglio) e si
riscrive tutto da "Description:" in giu' (i vecchi "Comments" spariscono: spesso erano sbagliati per noi).
Il testo si scrive senza codici colore e senza a capo: li aggiunge descrizione().
"""

# ---------------------------------------------------------------------------------------------------------
# skillinfolist.lub: valori da cambiare (uno per livello). Devono coincidere con il server.
INFO = {
    "LK_SPIRALPIERCE": {"AttackRange": "{ 6, 6, 6, 6, 6 }"},
    "PA_SHIELDCHAIN": {"AttackRange": "{ 6, 6, 6, 6, 6 }"},
    "MO_FINGEROFFENSIVE": {"AttackRange": "{ 10, 10, 10, 10, 10 }"},
    "RG_RAID": {"SpAmount": "{ 15, 15, 15, 15, 15 }"},
    # Proposte del foglio delle skill (30/11/2026)
    "SM_BASH": {"SpAmount": "{ 5, 5, 5, 5, 5, 10, 10, 10, 10, 10 }"},
    "AL_HEAL": {"SpAmount": "{ 8, 11, 14, 18, 21, 26, 30, 33, 37, 40 }"},
    "AL_INCAGI": {"SpAmount": "{ 9, 12, 15, 18, 21, 30, 37, 45, 55, 70 }"},
    "AL_BLESSING": {"SpAmount": "{ 18, 22, 27, 33, 38, 45, 52, 62, 80, 102 }"},
    "AC_CONCENTRATION": {"SpAmount": "{ 20, 20, 20, 30, 30, 30, 40, 40, 50, 50 }"},
    "AC_SHOWER": {"SpAmount": "{ 18, 18, 18, 18, 18, 18, 18, 18, 18, 18 }"},
    "KN_BRANDISHSPEAR": {"SpAmount": "{ 13, 14, 15, 16, 17, 18, 19, 20, 21, 22 }"},
    "KN_SPEARSTAB": {"AttackRange": "{ 6, 6, 6, 6, 6, 6, 6, 6, 6, 6 }"},
    "CR_HOLYCROSS": {"SpAmount": "{ 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 }"},
    "CR_GRANDCROSS": {"SpAmount": "{ 25, 31, 37, 44, 50, 55, 60, 66, 72, 79 }"},
    # Un livello solo, ma SP e portata restano per tutti i vecchi livelli: chi aveva gia' imparato Providence 5
    # o Gospel 10 li ha ancora (finche' non fa il reset), e se la lista e' piu' corta del livello lo script della
    # finestra delle skill si ferma (spariscono le schede dopo quella della prima classe).
    "CR_PROVIDENCE": {"MaxLv": "1", "SpAmount": "{ 30, 30, 30, 30, 30 }", "AttackRange": "{ 9, 9, 9, 9, 9 }"},
    # Proposte accettate il 01/12/2026: Steel Body a un livello (SP e portata per tutti i vecchi livelli, come sopra)
    "MO_STEELBODY": {"MaxLv": "1", "SpAmount": "{ 200, 200, 200, 200, 200 }", "AttackRange": "{ 1, 1, 1, 1, 1 }"},
    "MO_BODYRELOCATION": {"_NeedSkillList": "{\n\t\t\t{ SKID.MO_SPIRITSRECOVERY,2 },\n\t\t\t{ SKID.MO_EXTREMITYFIST,3 },"
                                            "\n\t\t\t{ SKID.MO_STEELBODY,1 }\n\t\t}"},
    # Gunslinger (01/12/2026): Flip the Coin a un livello (SP e portata per i vecchi livelli, come sopra); le skill
    # che la chiedevano a 2-5 la chiedono a 1; Desperado con meno SP
    "GS_GLITTERING": {"MaxLv": "1"},
    "GS_BULLSEYE": {"_NeedSkillList": "{\n\t\t\t{ SKID.GS_GLITTERING,1 },\n\t\t\t{ SKID.GS_TRACKING,10 }\n\t\t}"},
    "GS_MADNESSCANCEL": {"_NeedSkillList": "{\n\t\t\t{ SKID.GS_GATLINGFEVER,10 },\n\t\t\t{ SKID.GS_GLITTERING,1 }\n\t\t}"},
    "GS_ADJUSTMENT": {"_NeedSkillList": "{\n\t\t\t{ SKID.GS_GLITTERING,1 },\n\t\t\t{ SKID.GS_DISARM,5 }\n\t\t}"},
    "GS_INCREASING": {"_NeedSkillList": "{\n\t\t\t{ SKID.GS_GLITTERING,1 },\n\t\t\t{ SKID.GS_SNAKEEYE,10 }\n\t\t}"},
    "GS_DESPERADO": {"SpAmount": "{ 20, 22, 24, 26, 28, 30, 32, 34, 36, 38 }"},
    "PA_GOSPEL": {"MaxLv": "1", "SpAmount": "{ 180, 180, 180, 180, 180, 180, 180, 180, 180, 180 }",
                  "AttackRange": "{ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1 }"},
    # Proposte accettate il 13/12/2026. Fire Ball a 5 livelli: SP e portata restano per 10 (come Providence)
    "MG_FIREBALL": {"MaxLv": "5"},
    "MG_SAFETYWALL": {"_NeedSkillList": "{\n\t\t\t{ SKID.MG_SOULSTRIKE,5 }\n\t\t}"},
    "BA_DISSONANCE": {"_NeedSkillList": "{\n\t\t\t{ SKID.BA_MUSICALLESSON,1 }\n\t\t}"},
    "DC_UGLYDANCE": {"_NeedSkillList": "{\n\t\t\t{ SKID.DC_DANCINGLESSON,1 }\n\t\t}"},
    "BD_ENCORE": {"_NeedSkillList": "{}"},
    "RG_INTIMIDATE": {"_NeedSkillList": "{\n\t\t\t{ SKID.RG_BACKSTAP,4 }\n\t\t}"},
    "AS_SONICBLOW": {"SpAmount": "{ 17, 18, 19, 20, 21, 22, 23, 24, 25, 26 }"},
    "AS_SPLASHER": {"SpAmount": "{ 22, 24, 26, 28, 30, 32, 34, 36, 38, 40 }"},
    "BS_WEAPONPERFECT": {"SpAmount": "{ 10, 12, 14, 16, 18 }"},
    "BS_OVERTHRUST": {"SpAmount": "{ 10, 12, 14, 16, 18 }"},
    # Sage (15/12/2026): le quattro Endow a un livello (SP e portata restano per i vecchi livelli, come Providence);
    # Volcano, Deluge e Violent Gale le chiedono a 1
    "SA_FLAMELAUNCHER": {"MaxLv": "1"},
    "SA_FROSTWEAPON": {"MaxLv": "1"},
    "SA_LIGHTNINGLOADER": {"MaxLv": "1"},
    "SA_SEISMICWEAPON": {"MaxLv": "1"},
    "SA_VOLCANO": {"_NeedSkillList": "{\n\t\t\t{ SKID.SA_FLAMELAUNCHER,1 }\n\t\t}"},
    "SA_DELUGE": {"_NeedSkillList": "{\n\t\t\t{ SKID.SA_FROSTWEAPON,1 }\n\t\t}"},
    "SA_VIOLENTGALE": {"_NeedSkillList": "{\n\t\t\t{ SKID.SA_LIGHTNINGLOADER,1 }\n\t\t}"},
    # Proposte accettate il 16/12/2026. Weapon Refine a 5 livelli: SP e portata restano per 10 (come Providence)
    "PF_MINDBREAKER": {"SpAmount": "{ 30, 40, 50, 60, 70 }"},
    "PF_MEMORIZE": {"_NeedSkillList": "{\n\t\t\t{ SKID.SA_ADVANCEDBOOK,5 },\n\t\t\t{ SKID.SA_FREECAST,5 }\n\t\t}"},
    "WS_CARTBOOST": {"SpAmount": "{ 30 }"},
    "WS_WEAPONREFINE": {"MaxLv": "5"},
    "BS_ADRENALINE2": {"Type": "\"Quest\"", "_NeedSkillList": "{}"},
}

# skilltreeview.lub: skill tolte o spostate fra le schede (oltre alle NUOVE). "togli": nomi; "metti": posizione -> nome
ALBERO = {
    "JT_BARD": {"togli": ["BD_ADAPTATION"]},
    "JT_DANCER": {"togli": ["BD_ADAPTATION"]},
    # Preserve dal Rogue (13/12/2026): nella scheda del Rogue accanto a Plagiarism, tolta da quella dello Stalker
    "JT_ROGUE": {"metti": {37: "ST_PRESERVE"}},
    "JT_ROGUE_H": {"togli": ["ST_PRESERVE"]},
    # Tomahawk Throwing (15/12/2026): skill platinum del Blacksmith, in alto a destra nella sua scheda
    "JT_BLACKSMITH": {"metti": {6: "ITM_TOMAHAWK"}},
}


def _lv(valori, testo):
    """Righe dei livelli da un modello: testo con {} al posto del valore del livello."""
    return [testo.format(*(v if isinstance(v, tuple) else (v,))) for v in valori]


# Canzoni classiche (13/12/2026): area che segue chi canta, 9x9 (una cella in piu'), 180 s, effetto che resta 60 s
_SONG_FINE = ("While performing you walk at normal speed and can use any skill. To stop it, use the same song "
              "again, start another song or use an attack skill (Musical Strike and Throw Arrow do not stop it).")
SONG_AIUTO = ("Project NT: the song covers a 9x9 area around you that moves with you, and it affects you too. It "
              "plays for 180 seconds; whoever leaves the area keeps the effect for 60 more seconds. " + _SONG_FINE)
SONG_NEMICI = ("Project NT: the song covers a 9x9 area around you that moves with you and plays for 180 "
               "seconds. " + _SONG_FINE)

# ---------------------------------------------------------------------------------------------------------
# skilldescript.lub: per skill "desc" (testo), "lv" (righe dei livelli), facoltativi "max" (nuovo livello
# massimo), "target" (nuova riga Target), "note" (testo dopo i livelli), "testa" (intestazione, per le skill che nel file non ne hanno),
# "tieni_livelli" (True: restano le righe [Lv] originali, si cambia solo il testo),
# "req" (nuova riga dei requisiti, senza "Requirement: "), "tipo" (nuova riga Type, con i colori).
DESCRIZIONI = {
    # ----- Swordman -----
    "SM_SWORD": {
        "desc": "Increases ATK while using a One-Handed Sword or a Dagger. The bonus is part of your ATK "
                "(shown in the status window), so skills multiply it.",
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "SM_TWOHAND": {
        "desc": "Increases ATK while using a Two-Handed Sword. The bonus is part of your ATK (shown in the "
                "status window), so skills multiply it.",
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "SM_RECOVERY": {
        "desc": "Restores HP every 10 seconds while idle; Max HP affects the amount. Also increases the HP "
                "you receive from Heal and Sanctuary.",
        "lv": _lv([(5 * i, f"{0.2 * i:.1f}", 2 * i) for i in range(1, 11)],
                  "HP +{} +{}% Max HP, Heal received +{}%"),
    },
    "SM_BASH": {
        "desc": "Hits an enemy with crushing force. If Fatal Blow is learned, Bash can Stun the target from "
                "Level 6. Costs 5 SP up to Level 5, then 10 SP.",
        "lv": _lv([(d, 5 * i) for i, d in enumerate([200, 240, 280, 320, 360, 400, 440, 480, 520, 560], 1)],
                  "{}% damage, +{}% HIT"),
    },
    "SM_MAGNUM": {
        "desc": "Drains a small amount of HP to deal Fire damage to all enemies in a 5x5 area around you, with "
                "the same damage on every target, and pushes them 2 cells back. For 10 seconds your weapon "
                "gets 20% extra Fire damage.",
        "lv": _lv([(d, 100 + 10 * i) for i, d in enumerate([220, 240, 260, 280, 300, 320, 340, 360, 380, 400], 1)],
                  "{}% damage, {}% Accuracy Bonus"),
    },
    "SM_ENDURE": {
        "desc": "Removes the attack and movement delay caused by receiving damage. For players it does not "
                "end after a number of hits. Disabled in War of Emperium, but still gives the MDEF bonus.",
        "lv": _lv([(i, i) for i in range(1, 11)], "{} sec, MDEF +{}"),
    },
    # ----- Mage -----
    "MG_FIREBALL": {
        "max": 5,
        "desc": "Fire damage on the target and on all enemies in a 5x5 area around it. 1 sec Cast Time and "
                "1 sec After Cast Delay at every level.",
        "lv": _lv([120, 165, 210, 255, 300], "{}% MATK"),
    },
    "MG_FIREWALL": {
        "desc": "Creates a fire barrier that deals Fire magic damage to enemies who touch it and pushes them "
                "back 2 cells (Undead are not pushed). Lasts 4 seconds +1 per level.",
        "lv": _lv([50, 56, 61, 67, 72, 78, 83, 89, 94, 100], "{}% MATK per hit"),
    },
    # ----- Archer -----
    "AC_CONCENTRATION": {
        "desc": "Temporarily increases AGI and DEX and reveals hidden characters in a 3x3 area around you.",
        "lv": _lv([(3 + i, 60 + 20 * i) for i in range(10)], "AGI and DEX +{}% for {} sec"),
        "note": "SP: 20 / 20 / 20 / 30 / 30 / 30 / 40 / 40 / 50 / 50.",
    },
    "AC_SHOWER": {
        "desc": "Hits all enemies in a 5x5 area around the target, without pushing them back. Requires a Bow "
                "and consumes 1 Arrow. Costs 18 SP.",
        "lv": _lv([70, 80, 90, 100, 105, 115, 130, 155, 170, 205], "{}% damage"),
    },
    # ----- Acolyte -----
    "AL_DEMONBANE": {
        "desc": "Increases ATK against Undead and Demon monsters. The bonus is added at the start of the "
                "damage formula, so skills multiply it.",
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "AL_RUWACH": {
        "desc": "Summons a Holy Spirit that reveals hidden characters in a 5x5 area around you for 10 seconds. "
                "It does not damage the revealed enemies.",
        "lv": [],
    },
    "AL_INCAGI": {
        "desc": "Increases Movement and Attack Speed and AGI. Cast it on yourself or on a party member and it "
                "goes to every party member on screen; on anyone else it works on the target only. Drains "
                "15 HP from the caster and fails with less than 16 HP.",
        "lv": _lv([(2 + i, d) for i, d in enumerate([90, 110, 130, 150, 170, 190, 210, 230, 270, 300], 1)],
                  "AGI +{}, {} sec"),
    },
    "AL_HOLYWATER": {
        "desc": "Turns every Empty Bottle in your inventory into Holy Water, all at once. You must stand in "
                "water.",
        "lv": [],
    },
    "AL_BLESSING": {
        "desc": "Increases STR, DEX and INT and removes Curse and Stone Curse (only on the second stage). Cast "
                "it on yourself or on a party member and it goes to every party member on screen; on anyone "
                "else (and on monsters) it works on the target only.",
        "lv": _lv([(i, d) for i, d in enumerate([90, 110, 130, 150, 170, 190, 210, 230, 270, 300], 1)],
                  "STR, DEX, INT +{}, {} sec"),
    },
    "AL_CRUCIS": {
        "desc": "Reduces the DEF of Undead element and Demon monsters around you.",
        "lv": _lv([(14 + 4 * i, c) for i, c in enumerate([24, 27, 30, 34, 37, 40, 45, 50, 69, 80])],
                  "DEF -{}%, {}% chance"),
    },
    "AL_ANGELUS": {
        "desc": "Increases the Max HP of you and your party members on screen. Lasts 30 seconds per level.",
        "lv": _lv([(50 * i, 30 * i) for i in range(1, 11)], "Max HP +{}, {} sec"),
    },
    "AL_HOLYLIGHT": {
        "desc": "Holy magic damage on the target and on all enemies in a 3x3 area around it: 250% MATK, 0.75 "
                "sec Cast Time. Cancels Kyrie Eleison on the target.",
        "lv": [],
    },
    # ----- Merchant -----
    "MC_IDENTIFY": {
        "desc": "Identifies an unknown item. Platinum skill: it costs no skill points, the Platinum Skill NPC "
                "in Prontera gives it to every Merchant class.",
        "lv": [],
    },
    "MC_MAMMONITE": {
        "desc": "Strikes a single target with a strong blow that costs some Zeny.",
        "lv": _lv([(300 + 50 * i, 100 * (i + 1)) for i in range(10)], "{}% damage, {} Zeny"),
    },
    "MC_CARTREVOLUTION": {
        "desc": "Smashes the Pushcart into the target, hitting all enemies in a 3x3 area around it without "
                "pushing them back. 250% ATK, plus up to +100% with a full cart (350% at most).",
        "lv": [],
    },
    # ----- Thief -----
    "TF_POISON": {
        "desc": "Poison damage on the target and on all enemies in a 3x3 area around it, with a chance to "
                "Poison them.",
        "lv": _lv([(14 + 4 * i, a) for i, a in enumerate([60, 75, 90, 105, 120, 135, 150, 165, 180, 195])],
                  "{}% chance, 100% ATK +{} ATK"),
    },
    "TF_PICKSTONE": {
        "desc": "Picks up a Stone from the ground. Stones weigh 2.",
        "lv": [],
    },
    # ----- Knight -----
    "KN_SPEARMASTERY": {
        "desc": "Increases ATK while using a Spear, on foot or riding. The bonus is part of your ATK (shown "
                "in the status window), so skills multiply it.",
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "KN_PIERCE": {
        "desc": "Thrusts the spear into an enemy with extra hits depending on its size: 1 hit on small, 2 on "
                "medium, 3 on large monsters. Requires a Spear.",
        "lv": _lv([(100 + 20 * i, 5 * i) for i in range(1, 11)], "{}% damage, +{}% Accuracy"),
    },
    "KN_BRANDISHSPEAR": {
        "desc": "A powerful sweep made while riding a Peco Peco. Every enemy in the area takes the same damage; "
                "the area gets deeper with the level (cells beyond the first row). Requires a Spear.",
        "lv": _lv([(d, c) for d, c in zip(range(400, 671, 30), [2, 2, 2, 3, 3, 3, 4, 4, 4, 5])],
                  "{}% damage, {} cells deep"),
    },
    "KN_SPEARSTAB": {
        "desc": "Attacks an enemy up to 6 cells away with a forceful spear stab that also hits the enemies "
                "in between and knocks them back. Requires a Spear.",
        "lv": _lv(range(120, 301, 20), "{}% damage"),
    },
    "KN_SPEARBOOMERANG": {
        "desc": "Attacks an enemy from a distance by hurling a spear. Requires a Spear.",
        "lv": _lv([195, 260, 325, 390, 455], "{}% damage"),
    },
    "KN_BOWLINGBASH": {
        "desc": "Strikes an enemy so hard that it tumbles away and damages the enemies in its path. No gutter "
                "lines: the chain works anywhere around you.",
        "lv": _lv(range(154, 551, 44), "{}% damage"),
    },
    "KN_RIDING": {
        "desc": "Enables riding a Peco Peco. At the Stylist in Prontera you can hide the Peco Peco: you look "
                "like you are on foot, but you are still riding (speed, weight, skills and penalties).",
        "lv": [],
    },
    "KN_CAVALIERMASTERY": {
        "desc": "Reduces the Attack Speed penalty while riding a Peco Peco (none at Level 5) and reduces "
                "After Cast Delay by 2% per level.",
        "lv": _lv([(40 - 10 * i, 2 * (i + 1)) for i in range(5)], "{}% ASPD penalty, -{}% After Cast Delay"),
    },
    # ----- Crusader -----
    "CR_SHIELDBOOMERANG": {
        "desc": "Throws the Shield at an enemy. The Shield's weight and refine add to the damage: Shield ATK = "
                "Base ATK + 4 x Refine + Shield weight. Requires a Shield.",
        "lv": _lv([(d, r) for d, r in zip([169, 208, 247, 286, 325], [3, 5, 7, 9, 11])], "{}% ATK, {} cells range"),
    },
    "CR_REFLECTSHIELD": {
        "desc": "Reflects part of the melee physical damage you receive back to the attacker. It does not "
                "reflect the attacks of MVPs and Mini Bosses. Requires a Shield.",
        "lv": _lv(range(13, 41, 3), "{}% damage reflected"),
    },
    "CR_HOLYCROSS": {
        "desc": "A double hit of Holy physical damage that can Blind the target. Double damage with a "
                "Two-Handed Spear. It can be a critical hit, shown with the critical numbers.",
        "lv": _lv([(d, 3 * i) for i, d in enumerate([120, 150, 180, 210, 240, 270, 300, 330, 360, 400], 1)],
                  "{}% ATK, {}% Blind chance"),
        "note": "SP: 3 at Level 1, +1 per level (12 at Level 10).",
    },
    "CR_SPEARQUICKEN": {
        "desc": "Increases Attack Speed with a Two-Handed Spear, and also CRIT and FLEE, for the duration.",
        "lv": _lv([(30 * i, 20 + i, 2 * i, 2 * i) for i in range(1, 11)], "{} sec, ASPD +{}%, CRIT +{}, FLEE +{}"),
    },
    "CR_PROVIDENCE": {
        "max": 1,
        "desc": "Self cast, no target needed: increases the resistance to Demon and Holy attacks of you and all "
                "your party members on screen for 180 seconds. You and the other Crusaders and Paladins get "
                "half the effect.",
        "target": "Caster and Party Members on screen",
        "lv": ["25% Resist (12% for Crusaders and Paladins), 180 sec"],
    },
    # ----- Hunter -----
    "HT_BEASTBANE": {
        "desc": "Increases ATK against Brute and Insect monsters. The bonus is added at the start of the "
                "damage formula, so skills multiply it.",
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "HT_BLITZBEAT": {
        "desc": "The Falcon attacks the target and the enemies around it. With a Bow, normal attacks can "
                "trigger it automatically (chance from LUK): the automatic Blitz Beat hits every target "
                "with full damage, it is not split. Falcon range: Vulture's Eye level +5.",
        "lv": _lv(range(1, 6), "{} hits"),
    },
    # ----- Bard -----
    "BA_MUSICALLESSON": {
        "desc": "Increases ATK while using a Musical Instrument and improves the effects of the songs. The "
                "bonus is part of your ATK (shown in the status window). There is no walking penalty while "
                "performing anymore.",
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "BA_MUSICALSTRIKE": {
        "desc": "Fires a powerful arrow at the enemy, ignoring part of its DEF. It hits all enemies in a 3x3 "
                "area around the target and the damage is divided among them. Can be used while singing and "
                "does not stop the song. The Arrow gives the element. Requires a Musical Instrument.",
        "lv": _lv([(d, 5 * i) for i, d in enumerate([150, 190, 230, 270, 310], 1)],
                  "{}% ATK, ignores {}% DEF"),
    },
    "DC_THROWARROW": {
        "desc": "Throws an arrow with the Whip, ignoring part of the enemy's DEF. It hits all enemies in a 3x3 "
                "area around the target and the damage is divided among them. Can be used while dancing and "
                "does not stop the dance. The Arrow gives the element. Requires a Whip.",
        "lv": _lv([(d, 5 * i) for i, d in enumerate([150, 190, 230, 270, 310], 1)],
                  "{}% ATK, ignores {}% DEF"),
    },
    # ----- Dancer -----
    # ----- Priest -----
    "PR_IMPOSITIO": {
        "desc": "Increases ATK and MATK of you and your party members on screen for 120 seconds.",
        "lv": _lv(range(5, 26, 5), "ATK and MATK +{}"),
    },
    "PR_MAGNUS": {
        "desc": "Summons a purifying cross on the ground that hits every enemy in it: all monsters, and "
                "players in PvP, War of Emperium and Battlegrounds. Demon and Undead targets take 30% more "
                "damage. Consumes 1 Blue Gemstone.",
        "tieni_livelli": True,
    },
    # ----- Monk -----
    "MO_CALLSPIRITS": {
        "desc": "Summons a Spirit Sphere, which can be used to amplify different skill abilities. Each Spirit "
                "Sphere adds 3 ATK. Hold down the skill's hotkey to keep casting it until you release the key.",
        "tieni_livelli": True,
    },
    "MO_ABSORBSPIRITS": {
        "desc": "Absorbs SP from Spirit Spheres: all the spheres of a Monk (yourself, or an enemy in PvP and "
                "WoE), 7 SP each. On monsters it has a 50% chance to give SP equal to twice the monster's "
                "level, and the monster does not get angry with you. Ineffective against Boss monsters.",
    },
    "MO_INVESTIGATE": {
        "desc": "Attacks an enemy with a massive psychic impact that inflicts more damage when the enemy has "
                "high Defense. Right after a Combo Finish or a Chain Crush Combo it works as a "
                "combo: instant cast on the current target. Consumes 1 Spirit Sphere.",
        "tieni_livelli": True,
    },
    "MO_FINGEROFFENSIVE": {
        "desc": "Fires Spirit Spheres at an enemy up to 10 cells away: one hit per skill level, but it "
                "consumes only 1 Spirit Sphere. 2 sec cast. Right after a Combo Finish or a Chain Crush "
                "Combo it works as a combo: instant cast on the current target.",
        "lv": _lv([(d, i) for i, d in enumerate([158, 210, 263, 315, 368], 1)], "{}% ATK per hit, {} hits"),
    },
    "MO_TRIPLEATTACK": {
        "desc": "Gives a chance to attack an enemy 3 times in one blow with normal attacks. The chance grows "
                "with the skill level, from 21% to 30%. After it, Chain Combo can follow.",
        "lv": _lv([(20 + i, 100 + 20 * i) for i in range(1, 11)], "{}% chance, {}% ATK"),
    },
    "MO_STEELBODY": {
        "max": 1,
        "desc": "Sets DEF and MDEF to 90 for 150 seconds, while reducing Movement and Attack Speed. Other "
                "skills cannot be used while it is active. Consumes 5 Spirit Spheres.",
        "lv": ["150 seconds duration"],
    },
    "MO_BLADESTOP": {
        "desc": "Immobilizes both the caster and an attacking enemy. Higher levels allow other skills during "
                "Blade Stop. Use Blade Stop again to cancel it (also while waiting for the attack). "
                "Ineffective against Boss monsters. Consumes 1 Spirit Sphere.",
        "tieni_livelli": True,
    },
    # ----- Assassin -----
    "AS_GRIMTOOTH": {
        "desc": "Strikes an enemy from Hiding with a Katar. Requires a Katar.",
        "lv": _lv([(d, i + 2) for i, d in enumerate([156, 182, 208, 234, 260], 1)], "{}% ATK, {} cells range"),
    },
    # ----- Rogue -----
    "RG_BACKSTAP": {
        "desc": "You move behind the target and strike it twice from behind. Never misses. Damage is halved "
                "with a Bow. Usable from Hiding, but it cancels Hiding.",
        "lv": _lv(range(250, 431, 20), "{}% ATK per hit, 2 hits"),
    },
    "RG_RAID": {
        "desc": "Usable only from Hiding (cancels it): hits the enemies in a 3x3 area around you, with a "
                "chance to Stun and Blind them. Costs 15 SP.",
        "lv": _lv([(d, s, b) for d, s, b in zip([280, 360, 440, 520, 600], [8, 11, 14, 17, 20],
                                                [13, 16, 19, 22, 25])], "{}% ATK, {}% Stun, {}% Blind"),
    },
    # ----- Blacksmith / Whitesmith -----


    # ----- Lord Knight -----
    "LK_SPIRALPIERCE": {
        "desc": "Five spiraling strikes that stop the enemy for a moment, from up to 6 cells away. Works with "
                "Spears and Two-Handed Swords. Damage depends only on DEX, the weapon weight and the level: "
                "refine does not count (Star Crumbs do). Formula (temporary): 80% of weapon weight x "
                "factor + (DEX / 10)^2.",
        "lv": _lv([180, 240, 300, 360, 420], "{}% factor x 5 hits"),
    },
    # ----- Paladin -----
    "PA_SHIELDCHAIN": {
        "desc": "Strikes an enemy 5 times with the Shield, from up to 6 cells away, with a +20% HIT bonus. "
                "Shield ATK = Base ATK + 4 x Refine + Shield weight. Requires a Shield.",
        "lv": _lv([143, 176, 209, 242, 275], "{}% damage per hit"),
    },
    "PA_GOSPEL": {
        "max": 1,
        "desc": "Sings a hymn that every 10 seconds gives one of 10 positive effects to party members and one "
                "of 10 negative effects to enemies around you. Silence cancels it. Costs 180 SP. Casting it "
                "removes your buffs and debuffs (Full Divest too), but you keep Magnificat, Assumptio, Kyrie "
                "Eleison, Aspersio, Suffragium, Impositio Manus, Blessing and Increase AGI.",
        "lv": ["100% activation chance, drains 45 HP / 35 SP every 10 seconds"],
        "note": "Positive: Heal 1000~9999 HP, removes negative effects, Lv 10 Increase AGI and Blessing, "
                "Holy armor, Holy weapon, +20 all stats, double HP, double SP, DEF +25% (10 sec), double ATK, "
                "HIT and FLEE +50, immunity to negative effects. Negative: 1500~8000 damage, Curse, Blind, "
                "Poison, Lv 10 Provoke, DEF 0, ATK -100%, HP -100%, FLEE 0, Stun, Sleep, Stone.",
    },
    # ----- Sniper -----
    "SN_SHARPSHOOTING": {
        "desc": "Shoots an arrow that hits all enemies on its path to the target, with +20 CRIT and possible "
                "critical damage. Needs a Bow and 1 Arrow, which gives the element.",
        "lv": _lv([250, 300, 350, 400, 450], "{}% ATK"),
    },
    # ----- Assassin Cross -----
    "ASC_BREAKER": {
        "desc": "A ranged attack made of two parts: physical damage from ATK and misc damage from INT. It "
                "hits a single target.",
        "tieni_livelli": True,
    },
    # ----- Clown / Gypsy -----
    "CG_ARROWVULCAN": {
        "desc": "Fires a flurry of arrows at an enemy. You can move again as soon as the first hit animation "
                "ends. Poem of Bragi reduces its After Cast Delay by 50% at most. Requires a Musical Instrument (Clown) "
                "or a Whip (Gypsy).",
        "tieni_livelli": True,
    },
}

for _s in ("BA_WHISTLE", "BA_ASSASSINCROSS", "BA_POEMBRAGI", "BA_APPLEIDUN", "DC_HUMMING", "DC_FORTUNEKISS",
           "DC_SERVICEFORYOU"):
    DESCRIZIONI.setdefault(_s, {"tieni_testo": True, "tieni_livelli": True, "note": SONG_AIUTO})
for _s in ("DC_DONTFORGETME",):
    DESCRIZIONI.setdefault(_s, {"tieni_testo": True, "tieni_livelli": True, "note": SONG_NEMICI})
# ----- Proposte accettate il 13/12/2026 -----
_MASTERY = ("The bonus is part of your ATK (shown in the status window) and is added at the start of the damage "
            "formula, so skills multiply it.")
DESCRIZIONI.update({
    "MG_NAPALMBEAT": {
        "desc": "Ghost magic damage on the target and on all enemies in a 3x3 area around it. The damage is "
                "divided among the targets. +50% damage against Undead.",
        "lv": _lv(list(zip(range(210, 301, 10), ["1.0", "1.0", "1.0", "0.9", "0.9", "0.8", "0.8", "0.7", "0.6",
                                                   "0.5"])), "{}% MATK, {} sec Cast Time"),
    },
    "MG_SOULSTRIKE": {
        "desc": "Ghost magic damage on a target: 150% MATK per hit. Extra damage against Undead.",
        "tieni_livelli": True,
    },
    "MG_SAFETYWALL": {
        "sostituisci": [("Napalm Beat 7, Soul Strike 5", "Soul Strike 5")],
        "tieni_testo": True, "tieni_livelli": True,
    },
    "MG_THUNDERSTORM": {
        "desc": "Drops lightning bolts on a 5x5 area, dealing Wind magic damage per hit.",
        "lv": _lv([(80 * i, f"{0.5 * i:.1f}") for i in range(1, 11)], "{}% MATK, {} sec Cast Time"),
    },
    "TF_STEAL": {
        "tieni_testo": True, "tieni_livelli": True,
        "note": "Project NT: using Steal does not stop your normal attacks.",
    },
    "CR_GRANDCROSS": {
        "tieni_testo": True, "tieni_livelli": True,
        "note": "Project NT: every enemy in the cross is always hit 3 times.",
    },
    "WZ_FIREPILLAR": {
        "tieni_testo": True, "tieni_livelli": True,
        "note": "Project NT: the explosion hits a 5x5 area (was 3x3) and deals 25% more damage.",
    },
    "WZ_SIGHTRASHER": {
        "tieni_testo": True,
        "lv": _lv(range(220, 401, 20), "{}% MATK"),
    },
    "BA_DISSONANCE": {
        "req": "Musical Lesson 1",
        "tieni_testo": True, "tieni_livelli": True,
        "note": "Project NT: the song covers a 9x9 area around you that moves with you. " + _SONG_FINE,
    },
    "DC_UGLYDANCE": {
        "req": "Dancing Lesson 1",
        "tieni_testo": True, "tieni_livelli": True, "note": SONG_NEMICI,
    },
    "BD_ENCORE": {"req": None, "tieni_testo": True},
    "DC_DANCINGLESSON": {
        "desc": "Increases ATK while using a Whip and improves the effects of the dances. " + _MASTERY + " There is "
                "no walking penalty while performing anymore.",
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "MO_IRONHAND": {
        "desc": "Increases ATK while using a Knuckle or bare hands. " + _MASTERY,
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "AM_AXEMASTERY": {
        "desc": "Increases ATK while using a One-Handed or Two-Handed Axe. " + _MASTERY,
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "AS_KATAR": {
        "desc": "Increases ATK while using a Katar. " + _MASTERY,
        "lv": _lv(range(3, 31, 3), "ATK +{}"),
    },
    "BS_WEAPONRESEARCH": {
        "desc": "Increases ATK and HIT with any weapon and the success rate of forging. " + _MASTERY,
        "lv": _lv([(2 * i, i) for i in range(1, 11)], "HIT/ATK +{}, +{}% Forge success"),
    },
    "BS_WEAPONPERFECT": {
        "desc": "Nullifies the damage reduction from monster size for you and your party members on screen.",
        "lv": _lv([(30 * i, 8 + 2 * i) for i in range(1, 6)], "{} sec, {} SP"),
    },
    "BS_OVERTHRUST": {
        "desc": "Increases the damage of you and your party members on screen. It never breaks the weapon.",
        "lv": _lv([(5 * i, 30 * i, 8 + 2 * i) for i in range(1, 6)], "Damage +{}%, {} sec, {} SP"),
    },
    "BS_MAXIMIZE": {
        "tieni_testo": True,
        "lv": _lv(range(2, 11, 2), "1 SP drained every {} seconds"),
    },
    "AM_DEMONSTRATION": {
        "desc": "Sets an area on fire, dealing Fire damage that adds a physical part (ATK) and a magical part "
                "(MATK). The flames do not push enemies back and can damage their Weapons. No Bottle Grenade "
                "needed. At most 4 Demonstrations can be active at the same time.",
        "lv": _lv(list(zip(range(120, 201, 20), range(200, 321, 30))),
                  "{}% ATK + {}% MATK, 1% chance to Break Weapon"),
    },
    "AM_ACIDTERROR": {
        "desc": "Throws acid at an enemy: a physical part (ATK) plus a magical part (MATK). It counts as a "
                "long-range physical attack: cards, weapon refine, ATK buffs and masteries count. The damage is "
                "always Neutral (the weapon element does not apply). Can cause Bleeding and break the enemy's "
                "Armor. No Acid Bottle needed.",
        "lv": _lv(list(zip(range(140, 301, 40), range(300, 421, 30), [3, 7, 10, 12, 13])),
                  "{}% ATK + {}% MATK, {}% Armor Break chance"),
    },
    "AS_VENOMDUST": {
        "desc": "Contaminates a targeted area with poison that Poisons the enemies that step in it. No Red "
                "Gemstone needed.",
        "tieni_livelli": True,
    },
    "AS_SPLASHER": {
        "target": "Enemies around the caster",
        "desc": "Every Poisoned enemy in a 15x15 area around you explodes at once, hitting the enemies in a 3x3 "
                "area around it with Poison damage. An enemy takes one hit for each explosion that reaches it, up "
                "to 4 hits. Cards and buffs count. The exploding enemies stay Poisoned, and each explosion can "
                "spread the Poison around it. While Poison React is active, each of its levels adds 1.25% damage "
                "per hit. No Red "
                "Gemstone needed.",
        "lv": _lv([(200 + 10 * i, 4 * i, f"{10 - 0.5 * i:g}") for i in range(1, 11)],
                  "{}% ATK per hit, {}% chance to spread Poison, {} sec cooldown"),
    },
    "AS_POISONREACT": {
        "desc": "For 3 minutes, when you are hit by a normal attack you have a 50% chance to strike back with "
                "Envenom Lv 5. The number of counterattacks is equal to the skill level; the skill ends when they "
                "run out. If a Poison element attack hits you, it is blocked and your next normal attack deals more "
                "damage and can Poison the target (this ends the skill). While active, Venom Splasher deals 1.25% "
                "more damage per hit for each level.",
        "lv": _lv(range(1, 11), "{} counterattacks, 3 min"),
    },
    "RG_INTIMIDATE": {
        "sostituisci": [("Back Stab 4, Raid 5", "Back Stab 4")],
        "tieni_testo": True, "tieni_livelli": True,
    },
})

# ----- Gunslinger: proposte accettate il 01/12/2026 -----
DESCRIZIONI.update({
    "GS_GLITTERING": {
        "max": 1,
        "desc": "Consumes 1 Zeny to flip a coin: 80% chance to gain 1 Coin. If it fails, you do not lose a "
                "Coin. You can have up to 10 Coins, each lasts 600 seconds. Coins are shown as glowing orbs "
                "around the caster.",
        "lv": ["80% success chance"],
    },
    "GS_TRIPLEACTION": {
        "desc": "Shoots an enemy 3 times in one attack: 200% ATK per hit (600% in total). One accuracy check "
                "for all 3 hits. Works with any firearm. Consumes 1 Coin and 1 Bullet.",
        "lv": ["3 hits of 200% ATK"],
    },
    "GS_BULLSEYE": {
        "req": "Flip the Coin 1, Tracking 10",
        "desc": "500% ATK against Brute and Demi-Human monsters and players (100% against the others). 0.1% "
                "chance to inflict Coma on Brute and Demi-Human targets, except Boss monsters. Can be used with "
                "any gun. Consumes 1 Coin and 1 Bullet.",
    },
    "GS_ADJUSTMENT": {
        "req": "Flip the Coin 1, Disarm 5",
        "desc": "For 30 seconds: FLEE +30, HIT -30, and 20% less damage from ranged physical attacks. Ends "
                "Madness Canceller. Consumes 2 Coins.",
    },
    "GS_MADNESSCANCEL": {
        "req": "Flip the Coin 1, Gatling Fever 10",
        "desc": "For 15 seconds: ATK +100, ASPD +20%, CRIT +10. You cannot move, but you can attack and use "
                "skills. Using it again ends it early (the Coins are still consumed). Ends Adjustment. "
                "Consumes 4 Coins.",
        "lv": ["15 sec, ATK +100, ASPD +20%, CRIT +10"],
    },
    "GS_INCREASING": {
        "req": "Flip the Coin 1, Snake's Eye 10",
        "desc": "Adds +20 HIT, +4 DEX and +4 AGI for 180 seconds. Consumes 2 Coins.",
        "lv": ["180 sec, HIT +20, DEX +4, AGI +4"],
    },
    "GS_MAGICALBULLET": {
        "target": "Caster",
        "tipo": "^339900Supportive^000000",
        "desc": "Toggle. While it is on, your attacks with bullets (normal attacks and skills) are of the "
                "Ghost element. Use it again to turn it off (no cost). Consumes 3 Coins when turned on.",
        "lv": ["Bullets become Ghost element until turned off"],
    },
    "GS_TRACKING": {
        "desc": "Carefully aims at a target to inflict devastating damage. Can be critical. The cast time is "
                "not reduced by DEX, but Poem of Bragi, Suffragium and cards reduce it. Requires a Revolver "
                "or Rifle.",
        "lv": _lv([(200 + 100 * i, c) for i, c in enumerate(["0.5", "0.61", "0.72", "0.83", "0.94", "1.06", "1.17",
                                                              "1.28", "1.39", "1.5"], 1)],
                  "{}% ATK, cast time {} sec"),
    },
    "GS_PIERCINGSHOT": {
        "desc": "Inflicts damage that ignores the target's DEF and has a chance of causing Bleeding. Requires "
                "a Revolver or Rifle.",
        "lv": _lv([(200 + 80 * i, 3 * i) for i in range(1, 6)], "{}% ATK, Bleeding chance {}%"),
    },
    "GS_RAPIDSHOWER": {
        "desc": "Attacks an enemy with 5 rapid fire shots (the damage is split into 5 hits). The delay after "
                "the skill is the same as your normal attack delay (1 sec at ASPD 100), down to 0.2 sec at "
                "ASPD 180. Consumes 5 Bullets. Requires a Revolver.",
        "tieni_livelli": True,
    },
    "GS_DESPERADO": {
        "desc": "Consumes 10 Bullets to perform a haphazard attack that may damage enemies within a 7x7 area "
                "around the caster, up to 10 strikes per enemy. Requires a Revolver.",
        "tieni_livelli": True,
        "note": "SP: 20 at Level 1, +2 per level (38 at Level 10).",
    },
})
# Sage e Tomahawk (proposte accettate il 15/12/2026, src/custom/projectnt_sage.hpp)
_ENDOW = ("Endows the weapon of a party member with {} element for 30 minutes. Always succeeds. "
          "Consumes 1 {}.")
_AUTOSPELL_LV = [
    "Level 4 Cold, Fire or Lightning Bolt",
    "Level 7 Bolts",
    "Level 7 Bolts, Level 2 Earth Spike",
    "Level 7 Bolts, Level 4 Earth Spike",
    "+ Level 5 Soul Strike",
    "+ Level 10 Soul Strike",
    "+ Level 2 Fire Ball",
    "+ Level 4 Fire Ball",
    "+ Level 5 Thunderstorm",
    "+ Level 2 Heaven's Drive",
]
DESCRIZIONI.update({
    "SA_ADVANCEDBOOK": {
        "desc": "Increases MATK and Attack Speed while using a Book.",
        "lv": _lv([(3 * i, f"{0.5 * i:g}") for i in range(1, 11)], "MATK +{}, ASPD +{}%"),
    },
    "SA_FREECAST": {
        "desc": "Enables moving and attacking during the casting of magic spells.",
        "lv": _lv([(35 + 5 * i, 50 + 5 * i) for i in range(1, 11)], "{}% Move Speed, {}% ASPD"),
    },
    "SA_AUTOSPELL": {
        "desc": "Autocasts the chosen magic spell by a certain chance while attacking enemies with physical "
                "attacks. Higher levels add more spells to the list; each level casts the spell at the level "
                "shown (or the level you learned, if lower). Spells cast through Auto Spell only consume 2/3 "
                "of the required SP. Spells that are not learned by the caster cannot be cast.",
        "lv": [f"{s} ({10 + 4 * n}% chance)" for n, s in enumerate(_AUTOSPELL_LV, 1)],
    },
    "SA_FLAMELAUNCHER": {"max": 1, "desc": _ENDOW.format("Fire", "Red Blood"), "lv": ["100% success, 30 minutes"]},
    "SA_FROSTWEAPON": {"max": 1, "desc": _ENDOW.format("Water", "Crystal Blue"), "lv": ["100% success, 30 minutes"]},
    "SA_LIGHTNINGLOADER": {"max": 1, "desc": _ENDOW.format("Wind", "Wind of Verdure"),
                           "lv": ["100% success, 30 minutes"]},
    "SA_SEISMICWEAPON": {"max": 1, "desc": _ENDOW.format("Earth", "Green Live"), "lv": ["100% success, 30 minutes"]},
    "SA_VOLCANO": {"req": "Flare Launcher 1", "tieni_testo": True, "tieni_livelli": True},
    "SA_DELUGE": {"req": "Frost Weapon 1", "tieni_testo": True, "tieni_livelli": True},
    "SA_VIOLENTGALE": {"req": "Lightning Loader 1", "tieni_testo": True, "tieni_livelli": True},
    "SA_DISPELL": {
        "desc": "Has a chance of canceling all magic effects cast on a target, including the equipment "
                "protections of Alchemist and Creator (Chemical Protection). Against players the chance is "
                "much lower. Consumes 1 Yellow Gemstone.",
        "lv": _lv([(50 + 10 * i, 5 + 5 * i) for i in range(1, 6)], "{}% success chance ({}% on players)"),
    },
    "ITM_TOMAHAWK": {
        "testa": ["^CC3399Requirement: Platinum Skill NPC^000000", "Skill Form: ^3F0099Active^000000",
                  "Type: ^FF0000Offensive^000000", "Target: ^6666CC1 Enemy^000000"],
        "desc": "Throws your weapon at an enemy up to 9 cells away, like the skill of the Tomahawk axe: "
                "a ranged attack with all the stats of a regular attack. Blacksmith and Whitesmith only.",
        "lv": ["100% ATK, 1 SP"],
    },
})

DESCRIZIONI.setdefault("BD_RICHMANKIM", {
    "tieni_testo": True, "tieni_livelli": True,
    "note": "Project NT: the ensemble covers an 11x11 area (was 9x9)."})


# ---------------------------------------------------------------------------------------------------------
# Skill NUOVE, che il client non ha (01/12/2026: skill platinum del Monk, src/custom/projectnt_monk.hpp).
# id e nome come in db/import/skill_db.yml (id sotto 5500: il client scarta gli altri al login); "albero" = (scheda, posizione nella griglia di 7 colonne);
# facoltativi "sp", "requisiti" e "tipo" (None = skill normale; se manca, skill da quest);
# "icona" = skill esistente da cui si copiano l'icona (texture) e lo sprite per la barra (crea_patch_client.py).
NUOVE = {
    "MO_COMBOREPEAT": {"id": 4901, "nome": "Combo Repeat", "albero": ("JT_MONK", 4), "icona": "mo_chaincombo"},
    "MO_COMBOSAVE": {"id": 4902, "nome": "Combo Save", "albero": ("JT_MONK", 18), "icona": "mo_combofinish"},
    "MO_RELOCATIONATTACK": {"id": 4903, "nome": "Relocation Target Attack", "albero": ("JT_MONK", 31),
                            "icona": "mo_bodyrelocation"},
    # Fluid Harmony (16/12/2026, src/custom/projectnt_armonia.hpp): una per il Bard e una per la Dancer
    "BA_FLUIDHARMONY": {"id": 4904, "nome": "Fluid Harmony", "albero": ("JT_BARD", 13), "icona": "ba_poembragi",
                        "tipo": None, "sp": 170, "requisiti": [("BA_POEMBRAGI", 10)]},
    "DC_FLUIDHARMONY": {"id": 4905, "nome": "Fluid Harmony", "albero": ("JT_DANCER", 13),
                        "icona": "dc_serviceforyou", "tipo": None, "sp": 170, "requisiti": [("DC_SERVICEFORYOU", 10)]},
}
_TESTA_PLATINUM = ["^CC3399Requirement: Platinum Skill NPC^000000", "Skill Form: ^3F0099Active^000000",
                   "Type: ^339900Supportive^000000", "Target: ^6666CCCaster^000000"]
DESCRIZIONI.update({
    "MO_COMBOREPEAT": {
        "testa": _TESTA_PLATINUM,
        "desc": "Use it right after a Triple Attack: your saved combo (see Combo Save) is done automatically, "
                "every skill as soon as the previous one allows it. It stops if the combo breaks (no spheres, "
                "no SP, target gone).",
    },
    "MO_COMBOSAVE": {
        "testa": _TESTA_PLATINUM,
        "desc": "Toggle. While it is on, it records the combo you do after a Triple Attack (from Chain Combo "
                "on). Use it again to turn it off: the last combo recorded is saved for Combo Repeat and shown "
                "in the chat.",
    },
    "MO_RELOCATIONATTACK": {
        "testa": _TESTA_PLATINUM,
        "desc": "Toggle. While it is on, Body Relocation is used on a monster instead of the ground: you move "
                "next to it (the free cell closest to you) and start attacking it at once. Use it again to "
                "turn it off.",
    },
})
# ----- Proposte accettate il 16/12/2026 -----
def _fluid(canzone, classe, arma):
    return {
        "testa": ["Max Level: 1", f"^CC3399Requirement: {canzone} 10^000000", "Skill Form: ^3F0099Active^000000",
                  "Type: ^0000FFSong Skill^000000", "Target: ^6666CCCaster and Party Members^000000",
                  "Range: ^7777779x9 AoE^000000"],
        "desc": f"{classe} skill that gives the effects of both Poem of Bragi and Service for You, as if they were "
                f"performed at Lv 10. Requires {arma}. Costs 170 SP.",
        "lv": ["Cast Time -(30 + DEX/10)%, After Cast Delay -(50 + INT/5)%, Max SP +(25 + INT/10)%, "
               "SP cost -(50 + INT/10)%"],
        "note": "Your Musical Lesson or Dancing Lesson improves all the effects. " + SONG_AIUTO,
    }


DESCRIZIONI.update({
    "BA_FLUIDHARMONY": _fluid("Poem of Bragi", "Bard", "a Musical Instrument"),
    "DC_FLUIDHARMONY": _fluid("Service for You", "Dancer", "a Whip"),
    "CR_ACIDDEMONSTRATION": {
        "desc": "Throws a Bottle Grenade and an Acid Bottle at an enemy. The damage grows with your INT and with the "
                "VIT of the target, is halved against players and never misses. Each level adds one hit and 1% chance "
                "to break the weapon and the armor of a player. It can be used once every 0.75 seconds and is not "
                "affected by Poem of Bragi. Consumes 1 Bottle Grenade and 1 Acid Bottle.",
        "lv": _lv([(i, i) for i in range(1, 11)], "{} hits, {}% chance to break"),
    },
    "HW_NAPALMVULCAN": {
        "desc": "Delivers multiple psychokinetic blows at an enemy and the enemies in a 3x3 area around it, with a "
                "chance of causing Curse. The skill level sets the number of hits.",
        "lv": _lv([(i, 5 * i) for i in range(1, 6)], "200% x {} MATK, {}% chance to Curse"),
    },
    "HW_GRAVITATION": {
        "desc": "Increases the gravity in a 5x5 area: it lowers the Attack Speed of enemies and deals continuous "
                "damage that ignores Defense. You are free to move, attack and cast as soon as the skill is cast, "
                "but only one field per caster can be active. The slowing effect does not work on Bosses. "
                "Consumes 1 Blue Gemstone.",
        "tieni_livelli": True,
    },
    "PF_MINDBREAKER": {
        "target": "1 Enemy or Party Member",
        "tipo": "^339900Supportive^000000 / ^FF0000Debuff^000000",
        "desc": "Increases the MATK of the target and lowers its Soft MDEF for 30 seconds. It can be used on party "
                "members (not on yourself) and on monsters, and always succeeds. Boss and Undead monsters are "
                "immune. Cannot be used in PvP, War of Emperium and Battleground.",
        "lv": _lv([(5 + 5 * i, 12 * i, 20 + 10 * i) for i in range(1, 6)], "MATK +{}%, Soft MDEF -{}%, {} SP"),
    },
    "PF_MEMORIZE": {"req": "Advanced Book 5, Free Cast 5", "tieni_testo": True},
    "BD_ENCORE": {
        "req": None,
        "desc": "Performs the last song or dance again at half SP cost. Used while you are performing, it only "
                "stops the song or dance.",
    },
    "HP_MEDITATIO": {
        "desc": "Increases your Max SP, your natural SP Recovery (always: standing, walking or sitting) and the "
                "power of your Heal.",
        "lv": _lv([(i, 3 * i, 2 * i) for i in range(1, 11)], "MaxSP +{}%, SP regen +{}%, Heal +{}%"),
    },
    "CH_CHAINCRUSH": {
        "desc": "Combination skill that can only be used after Combo Finish or Tiger Fist. Asura Strike, "
                "Investigate and Finger Offensive can follow it.",
        "tieni_livelli": True,
    },
    "WS_CARTBOOST": {
        "desc": "Increases Movement Speed for 150 seconds when a Pushcart is equipped. Debuffs that reduce "
                "Movement Speed cancel this effect. Costs 30 SP.",
    },
    "WS_WEAPONREFINE": {
        "max": 5,
        "desc": "Refines weapons (not armors). The success rate depends only on your Job Level: the same as the "
                "refining NPCs at Job Level 50, +0.5% for each Job Level above it. If the attempt fails, the weapon "
                "is destroyed. Needs 1 Phracon (Lv 1 weapons), 1 Emveretarcon (Lv 2) or 1 Oridecon (Lv 3-4).",
        "lv": _lv(range(2, 11, 2), "Up to +{}"),
    },
    "BS_ADRENALINE2": {
        "testa": ["^CC3399Requirement: Platinum Skill NPC^000000", "Skill Form: ^3F0099Active^000000",
                  "Type: ^339900Supportive^000000", "Target: ^6666CCCaster^000000"],
        "desc": "Increases your Attack Speed with every Weapon by 30%, and by 20% the one of nearby party members "
                "with every Weapon except ranged ones. Does not stack with other skills that directly increase "
                "Attack Speed. Blacksmith and Whitesmith only.",
    },
    "ST_REJECTSWORD": {
        "desc": "When an enemy uses a Sword or a Dagger, you can halve the damage received and send the other half "
                "back. A total of 3 attacks can be deflected. It does not work against MVP and Mini Boss monsters.",
        "lv": _lv(range(15, 76, 15), "{}% chance"),
    },
})


def correggi_skillid(testo):
    """skillid.lub con gli id delle skill NUOVE."""
    crlf = "\r\n" in testo
    testo = testo.replace("\r\n", "\n")
    righe = "".join(f"\t{n} = {s['id']},\n" for n, s in NUOVE.items() if f"\t{n} = " not in testo)
    assert testo.count("SKID = {\n") == 1
    testo = testo.replace("SKID = {\n", "SKID = {\n" + righe, 1)
    return testo.replace("\n", "\r\n") if crlf else testo


def correggi_skilltreeview(testo):
    """skilltreeview.lub con le skill NUOVE e i cambi di ALBERO nelle schede delle classi."""
    import re
    crlf = "\r\n" in testo
    testo = testo.replace("\r\n", "\n")
    posti = [(s["albero"][0], s["albero"][1], n) for n, s in NUOVE.items()]
    posti += [(scheda, pos, n) for scheda, c in ALBERO.items() for pos, n in c.get("metti", {}).items()]
    for scheda, c in ALBERO.items():
        testa = f"\t[JOBID.{scheda}] = {{\n"
        assert testo.count(testa) == 1, scheda
        a = testo.index(testa) + len(testa)
        b = testo.index("\n\t}", a)
        blocco = testo[a:b]
        for n in c.get("togli", []):
            blocco = re.sub(r"\t\t\[\d+\] = SKID\." + n + r",?\n?", "", blocco)
        blocco = blocco.rstrip("\n").rstrip(",")  # l'ultima voce senza virgola
        testo = testo[:a] + blocco + testo[b:]
    for scheda, pos, n in posti:
        testa = f"\t[JOBID.{scheda}] = {{\n"
        assert testo.count(testa) == 1, scheda
        a = testo.index(testa) + len(testa)
        b = testo.index("\n\t}", a)
        if f"SKID.{n}," in testo[a:b]:
            continue
        assert f"[{pos}] =" not in testo[a:b], (scheda, pos)
        testo = testo[:a] + f"\t\t[{pos}] = SKID.{n},\n" + testo[a:]
    return testo.replace("\n", "\r\n") if crlf else testo


# ---------------------------------------------------------------------------------------------------------
LARGHEZZA = 46  # caratteri per riga nella finestra delle skill (come i testi originali)


def _a_capo(testo, larghezza=LARGHEZZA, prima=None):
    """Divide in righe; la prima puo' essere piu' corta (c'e' il prefisso "Description: " o "[Lv n]: ")."""
    righe, riga = [], ""
    for parola in testo.split():
        limite = larghezza if righe or prima is None else prima
        if riga and len(riga) + 1 + len(parola) > limite:
            righe.append(riga)
            riga = parola
        else:
            riga = f"{riga} {parola}" if riga else parola
    if riga:
        righe.append(riga)
    return righe


def _colorato(prefisso, testo, larghezza=LARGHEZZA):
    """Righe con il testo grigio: prefisso sulla prima, ^000000 sull'ultima (il colore vale fino a li')."""
    righe = _a_capo(testo, larghezza, larghezza - len(prefisso))
    righe[0] = f"{prefisso}^777777{righe[0]}"
    righe[-1] += "^000000"
    return righe


def descrizione(originale, spec):
    """Nuove righe del blocco di una skill (senza virgolette) da quelle originali e dalla voce di DESCRIZIONI."""
    if "testa" in spec:
        testa = [originale[0]] + spec["testa"]
        corpo = []
    else:
        k = next((i for i, r in enumerate(originale) if r.startswith("Description:")), len(originale))
        testa, corpo = originale[:k], originale[k:]
    if "max" in spec:
        testa = [f"Max Level: {spec['max']}" if r.startswith("Max Level:") else r for r in testa]
    for a, b in spec.get("sostituisci", []):
        assert any(a in r for r in testa), a
        testa = [r.replace(a, b) for r in testa]
    if "req" in spec and spec["req"] is None:  # niente requisiti
        testa = [r for r in testa if "Requirement:" not in r]
    elif "req" in spec:
        k = next(k for k, r in enumerate(testa) if r.startswith("^CC3399Requirement:"))
        fine = k
        while testa[fine].rstrip().endswith(","):  # requisito che continua sulla riga dopo
            fine += 1
        testa = testa[:k] + [f"^CC3399Requirement: {spec['req']}^000000"] + testa[fine + 1:]
    if "tipo" in spec:
        testa = [f"Type: {spec['tipo']}" if r.startswith("Type:") else r for r in testa]
    if "target" in spec:
        testa = [f"Target: ^6666CC{spec['target']}^000000" if r.startswith("Target:") else r for r in testa]
    # parti del corpo originale: descrizione, livelli (da "[" fino alla prima riga vuota), commenti
    i_lv = next((i for i, r in enumerate(corpo) if r.startswith("[")), len(corpo))
    i_fine = next((i for i in range(i_lv, len(corpo)) if corpo[i] == ""), len(corpo))
    nuovo = list(testa)
    if spec.get("tieni_testo"):
        nuovo += corpo[:i_lv]
    else:
        nuovo += _colorato("Description: ", spec["desc"])
    if spec.get("tieni_livelli"):
        nuovo += corpo[i_lv:i_fine]
    else:
        for n, testo in enumerate(spec.get("lv", []), 1):
            nuovo += _colorato(f"[Lv {n}]: ", testo)
    if spec.get("note"):
        nuovo += [""] + _colorato("Comments: ", spec["note"])
    return nuovo


def correggi_skillinfo(testo):
    """skillinfolist.lub con i valori di INFO."""
    import re
    crlf = "\r\n" in testo
    testo = testo.replace("\r\n", "\n")
    for n, s in NUOVE.items():  # skill nuove: voce intera, da quest (come Ki Translation)
        if f"[SKID.{n}] = {{" not in testo:
            tipo = "" if s.get("tipo", "Quest") is None else "\t\tType = \"Quest\",\n"
            req = ",\n".join(f"\t\t\t{{ SKID.{r},{lv} }}" for r, lv in s.get("requisiti", []))
            req = f",\n\t\t_NeedSkillList = {{\n{req}\n\t\t}}" if req else ""
            voce = (f"\t[SKID.{n}] = {{\n\t\t\"{n}\",\n\t\tSkillName = \"{s['nome']}\",\n\t\tMaxLv = 1,\n"
                    f"{tipo}\t\tSpAmount = {{ {s.get('sp', 0)} }},\n\t\tbSeperateLv = false,\n"
                    f"\t\tAttackRange = {{ 1 }}{req}\n\t}},\n")
            assert testo.count("SKILL_INFO_LIST = {\n") == 1
            testo = testo.replace("SKILL_INFO_LIST = {\n", "SKILL_INFO_LIST = {\n" + voce, 1)
    for skill, campi in INFO.items():
        testa = f"\t[SKID.{skill}] = {{\n"
        assert testo.count(testa) == 1, skill
        a = testo.index(testa) + len(testa)
        b = testo.index("\n\t},", a)
        righe = testo[a:b].split("\n")
        for campo, valore in campi.items():
            nuova = f"\t\t{campo} = {valore},"
            k = next((k for k, r in enumerate(righe) if re.match(rf"\t\t{campo} *=", r)), None)
            if k is None:  # campo assente: va dopo MaxLv
                k = next(k for k, r in enumerate(righe) if re.match(r"\t\tMaxLv *=", r)) + 1
                assert righe[k - 1].endswith(","), skill
                righe.insert(k, nuova)
                continue
            # un campo su piu' righe finisce quando le graffe si chiudono
            aperte = 0
            for fine in range(k, len(righe)):
                aperte += righe[fine].count("{") - righe[fine].count("}")
                if aperte <= 0:
                    break
            ultima = fine == len(righe) - 1 or not righe[fine].rstrip().endswith(",")
            righe[k:fine + 1] = [nuova[:-1] if ultima else nuova]
        testo = testo[:a] + "\n".join(righe) + testo[b:]
    return testo.replace("\n", "\r\n") if crlf else testo


def _stringa(r):
    # le righe originali restano come sono (anche i loro \n); le nostre non hanno virgolette ne' barre
    return '"' + r + '"'


def correggi_skilldescript(testo):
    """skilldescript.lub con i testi di DESCRIZIONI. Ogni blocco e' una lista di stringhe Lua tra graffe,
    su una riga sola ({ "Nome" }) o su piu' righe."""
    import re
    crlf = "\r\n" in testo
    testo = testo.replace("\r\n", "\n")
    for n, s in NUOVE.items():  # skill nuove: un blocco con il solo nome, poi lo riempie DESCRIZIONI ("testa")
        if f"[SKID.{n}] = {{" not in testo:
            assert testo.count("SKILL_DESCRIPT = {\n") == 1
            testo = testo.replace("SKILL_DESCRIPT = {\n",
                                  f"SKILL_DESCRIPT = {{\n\t[SKID.{n}] = {{\n\t\t\"{s['nome']}\"\n\t}},\n", 1)
    for skill, spec in DESCRIZIONI.items():
        m = re.search(r"\t\[SKID\." + skill + r"\] = \{(.*?)\n?\t?\},?\n", testo, re.S)
        assert m, skill
        dentro = m.group(1)
        originale = re.findall(r'"((?:[^"\\]|\\.)*)"', dentro)
        righe = descrizione(originale, spec)
        blocco = f"\t[SKID.{skill}] = {{\n" + ",\n".join("\t\t" + _stringa(r) for r in righe) + "\n\t},\n"
        testo = testo[:m.start()] + blocco + testo[m.end():]
    return testo.replace("\n", "\r\n") if crlf else testo
