"""Project NT: descrizioni nel client delle 220 carte ribilanciate (db/import/item_db.yml).

Ogni voce sostituisce le righe dell'effetto della carta nella traduzione inglese (ROenglishRE).
Restano quelle sotto: i blocchi dei "Card Set" (dopo la riga ^FFFFFF_^000000), Class, Compound on e Weight.
Le combo tra due o tre carte la traduzione le scrive insieme all'effetto: qui sono riscritte a mano.
SET_SOSTITUZIONI cambia una riga dentro il blocco di un Card Set (per i set ribilanciati).
Le usa carte_evolved.voci_client() (lanciato da crea_patch_client.py) per scrivere SystemEN/itemInfo_C.lua.
Se cambi lo script di una carta, cambia anche la sua descrizione qui e rifai il client.
"""

S = "^008800"   # nome di una skill o di una carta
R = "^6666CC"   # razza o tipo di mostro
F = "^000000"   # fine colore


def sk(nome):
    return S + nome + F


def rz(nome):
    return R + nome + F


def crit(razza, n):
    return ["Critical damage +15%", f"Critical +{n} against {rz(razza)} monsters"]


def sp_kill(razza):
    return [f"Gain 8 SP each time a {rz(razza)} monster is killed by a melee physical attack.",
            "Drains 5 SP when the item is unequipped."]


def quando_colpito(stato, perc=12):
    return [f"{perc}% chance of inflicting ^FF0000{stato}^000000 on the attacker when receiving physical damage."]


def combo(carte, effetto):
    return f"Combo with {carte}: {effetto}"


DESCR = {
    4006: ["VIT +1", "LUK +1", combo(sk("Eclipse Card"), "VIT +5")],  # Lunatic
    4020: [f"{sk('Envenom')} damage +25%"],  # Familiar
    4023: [f"{sk('Fire Bolt')}, {sk('Cold Bolt')} and {sk('Lightning Bolt')} damage +10%"],  # Baby Desert Wolf
    4025: ["ATK +15", "10% chance of inflicting ^FF0000Stun^000000 on the target when attacking physically.",
           combo(sk("Skeleton Prisoner Card"), "+6% chance of ^FF0000Sleep^000000 on the attacker when hit")],  # Skeleton
    4032: ["DEF +5", "Refine +7 or higher: DEF +5 more", "Refine +9 or higher: DEF +5 more"],  # Ambernite
    4036: ["Healing items restore 5% more HP and SP"],  # Muka
    4038: ["Healing items restore 30% more HP"],  # Zombie
    4039: [f"{sk('Magnus Exorcismus')} damage +15%"],  # Stainer
    4040: [f"Enables use of Level 1 {sk('Teleport')}.", f"Enables use of Level 2 {sk('Warp Portal')}."],  # Creamy
    4041: [f"{sk('Cart Revolution')} damage +50%"],  # Coco
    4042: [f"Physical damage against {rz('Steel Chonchon')} +20%"],  # Steel Chonchon
    4046: [f"{sk('Shield Chain')} damage +10%"],  # Martin
    4048: [f"Enables use of Level 10 {sk('Envenom')}."],  # Poison Spore
    4053: [f"Enables use of Level 3 {sk('Heal')}.", "SP consumption of all skills +25%"],  # Vitata
    4061: ["DEF +7", "The armor cannot be destroyed in battle."],  # Cornutus
    4067: [sk("Heaven's Drive") + " damage +30%"],  # Megalodon
    4071: [f"+30% Base and Job EXP from {rz('Orc Zombie')} (to the player who lands the killing blow)."],  # Orc Zombie
    4072: ["ATK +10", "The weapon cannot be destroyed in battle."],  # Golem
    4073: ["HIT +10"],  # Pirate Skeleton
    4075: [f"{sk('Mammonite')} damage +20%"],  # Argos
    4078: [f"Physical damage against {rz('Savage')} and {rz('Savage Babe')} +20%"],  # Savage
    4084: [f"Enables use of Level 7 {sk('Magnum Break')}."],  # Marine Sphere
    4087: ["Immune to ^663399Confusion^000000.", "Damage taken from ^CC5500Earth^000000 elemental attacks -15%",
           f"{sk('Finger Offensive')} damage +10%"],  # Giearth
    4090: [f"Physical damage against {rz('Munak')} and {rz('Bongun')} +20%"],  # Munak
    4110: [f"{sk('Holy Cross')} SP cost -10%"],  # Ghoul
    4113: [f"{sk('Magnum Break')} damage +10%"],  # Marionette
    4115: ["5% chance of gaining 15% of the physical damage dealt as HP."],  # Hunter Fly
    4117: [f"Enables Level 2 {sk('Double Attack')}.",
           "If Double Attack is learned at a higher level, that level is used."],  # Sidewinder
    4119: ["Enchants the armor with the ^777777Shadow^000000 element.", "INT +1"],  # Bathory
    4123: ["The wearer does not flinch when hit (like Endure)."],  # Eddga
    4125: [f"Physical damage against {rz('Demihuman')}, {rz('Brute')}, {rz('Plant')} and {rz('Insect')} monsters +12%"],  # Deviace
    4129: ["AGI +3", "Critical +1", "Refine +7 or higher: Critical +5 instead", "Refine +9 or higher: Critical +7 instead"],  # Bapho Jr.
    4131: ["Movement speed +25%", "MaxHP +20%", "MaxSP +20%"],  # Moonlight Flower
    4134: ["15% chance of gaining 5% of the physical damage dealt as SP."],  # Dracula
    4137: ["Ignores the size penalty on physical damage.", f"{sk('Soul Breaker')} damage +15%"],  # Drake
    4139: [f"Enables use of Level 10 {sk('Overcharge')}."],  # Joker
    4144: ["HP and SP are fully restored when resurrected.", f"{sk('Soul Breaker')} damage +20%"],  # Osiris
    4146: ["20% chance of reflecting single-target magic cast on the wearer."],  # Maya
    4148: ["SP consumption of all skills -50%"],  # Pharaoh
    4150: ["DEF +5", "MDEF +5", "Refine +9 or higher: DEF +5 more"],  # Goat
    4152: [f"{sk('Back Stab')} damage +15%"],  # Galapago
    4153: ["ATK +5", f"Physical damage against {rz('Anolian')} +30%"],  # Crab
    4154: ["Candies restore 200% more HP.",
           f"3% chance of getting a {sk('Candy')} and 1% chance of a {sk('Candy Cane')} when killing {rz('Demihuman')} monsters."],  # Dumpling Child
    4156: crit("Formless", 7),  # Goblin Steamrider
    4157: crit("Undead", 7),  # Goblin Archer
    4159: ["AGI +2", "Refine +9 or higher: AGI +3 more"],  # Nine Tail
    4161: [f"10% chance of auto casting Level 3 {sk('Gloria')} on yourself when receiving physical damage.",
           combo(sk("Peco Peco Card"), "DEF +3, VIT +3")],  # Grand Peco
    4162: quando_colpito("Blind") + [combo(sk("Bigfoot Card"), "+6% chance")],  # Grizzly
    4163: ["FLEE +5", "Critical +10",
           f"Swordman classes: 5% chance of auto casting Level 10 {sk('Bowling Bash')} when attacking physically."],  # Gryphon
    4165: sp_kill("Insect"),  # Gig
    4166: quando_colpito("Curse") + [combo(sk("Nightmare Card"), "+6% chance")],  # Nightmare Terror
    4167: sp_kill("Brute"),  # Nereid
    4169: ["Cast time -10%", combo(sk("Dark Lord Card"), "MaxHP +20%, MaxSP +20%, cast time -10%")],  # Dark Illusion
    4170: quando_colpito("Stone Curse"),  # Dark Frame
    4171: ["10% chance of destroying 10% of the target's SP when attacking physically.",
           "Sage classes: gain 1 SP with each physical attack."],  # Dark Priest
    4172: ["Critical damage +25%", "Drains 1 SP with each physical attack."],  # The Paper
    4173: quando_colpito("Sleep"),  # Demon Pungus
    4175: [f"2% chance of auto casting Level 10 {sk('Envenom')} when attacking physically.",
           f"{sk('Envenom')} pushes the target back 5 cells."],  # Poisonous Toad
    4176: crit("Dragon", 12),  # Dullahan
    4177: [f"1% chance of getting a {sk('Green Live')} when killing {rz('Plant')} monsters.",
           f"{sk('Spiral Pierce')} damage +10%"],  # Dryad
    4180: sp_kill("Dragon"),  # Driller
    4181: quando_colpito("Silence"),  # Disguise
    4182: sp_kill("Demon"),  # Diabolic
    4183: ["STR +3", combo(sk("Wolf Card"), "FLEE +18")],  # Vagabond Wolf
    4185: ["ATK +15"],  # Rideword
    4186: ["ATK + refine level of the item"],  # Raggler
    4188: [f"{sk('Meteor Storm')} damage +5%"],  # Leib Olmai
    4189: quando_colpito("Curse"),  # Wraith Dead
    4191: [f"5% chance of auto casting Level 5 {sk('Heal')} on yourself when receiving physical damage."],  # Loli Ruri
    4192: crit("Fish", 7),  # Rotar Zairo
    4193: [f"Super Novice: {sk('Bowling Bash')} damage +20%", combo(sk("Quve Card"), "MaxHP +300, MaxSP +60")],  # Lude
    4195: [f"{sk('Storm Gust')} damage +5%"],  # Leaf Cat
    4196: [f"{sk('Arrow Vulcan')} damage +10%"],  # Marin
    4197: ["LUK +5", combo(sk("Poring Card"), "FLEE +18")],  # Mastering
    4199: ["Natural HP and SP regeneration +10%", "Ranged physical damage +5%"],  # Merman
    4200: ["MDEF +7", "Refine +7 or higher: MDEF +5 more"],  # Megalith
    4201: quando_colpito("Stun"),  # Majoruros
    4203: ["ATK +15", f"5% chance of auto casting Level 3 {sk('Magnum Break')} when attacking physically.",
           "Level 10 if you have learned Magnum Break at level 10."],  # Mutant Dragonoid
    4208: ["MaxSP +10%", f"{sk('Thunderstorm')} damage +10%"],  # Miyabi Doll
    4209: [f"5% chance of auto casting Level 3 {sk('Frost Joker')} when attacking physically."],  # Violy
    4210: [f"{sk('Grimtooth')} damage +10%"],  # Wanderer
    4211: ["DEX +2", combo(sk("Rocker Card"), "FLEE +18")],  # Vocal
    4212: [f"7% chance of auto casting Level 5 {sk('Bash')} when attacking physically."],  # Bongun
    4213: quando_colpito("Silence"),  # Brilight
    4214: crit("Insect", 10),  # Bloody Murderer
    4216: quando_colpito("Freeze"),  # Sasquatch
    4217: [f"5% chance of auto casting Level 3 {sk('Heal')} on yourself when attacking physically."],  # Enchanted Peach Tree
    4220: ["DEF +5, plus 1 for each refine level of the item", "MDEF +2"],  # Solider
    4222: quando_colpito("Sleep") + [combo(sk("Skeleton Card"), "+6% chance")],  # Skeleton Prisoner
    4226: ["DEF +2", "Refine +6 or higher: DEX +1 for each refine level above +5"],  # Sting
    4227: ["Meat and Monster's Feed restore 100% more HP.",
           f"2% chance of getting {sk('Meat')} and 2% chance of " + sk("Monster's Feed") + f" when killing {rz('Brute')} monsters."],  # Spring Rabbit
    4229: ["INT +1", "Cast time -5%"],  # Tower Keeper
    4230: [f"{sk('Sonic Blow')} damage +5%"],  # Shinobi
    4231: [f"{sk('Spear Boomerang')} damage +20%"],  # Mi Gao
    4234: [f"10% chance of auto casting Level 3 {sk('Improve Concentration')} on yourself when receiving physical damage."],  # Anolian
    4237: [f"5% chance of auto casting Level 3 {sk('Impositio Manus')} on yourself when attacking physically.",
           combo(sk("Owl Baron Card"), f"Level 5 {sk('Impositio Manus')} instead")],  # Owl Duke
    4238: [f"10% chance of auto casting Level 1 {sk('Lex Aeterna')} on the target when attacking physically.",
           combo(sk("Owl Duke Card"), f"5% chance of Level 5 {sk('Impositio Manus')} on yourself")],  # Owl Baron
    4240: ["DEF +5, MDEF +5", "Refine +7 or higher: DEF +7, MDEF +7 instead",
           "Refine +9 or higher: DEF +9, MDEF +9 instead"],  # Arclouze
    4241: ["MaxHP +700", "VIT 77 or higher: healing items restore 30% more HP and SP"],  # Arc Angeling
    4242: ["VIT +3", "Refine +9 or higher: MaxHP +1500"],  # Apocalipse
    4244: ["MaxHP +700"],  # Alarm
    4246: crit("Demihuman", 7),  # Assaulter
    4247: ["ATK +5", f"Physical damage against {rz('Seal')} and {rz('Fur Seal')} +30%"],  # Aster
    4248: [f"{sk('Magnum Break')} damage +20%", combo(sk("Mummy Card"), f"{sk('Magnum Break')} damage +10% more")],  # Ancient Mummy
    4250: ["Damage taken from Large monsters -25%", "DEF +6"],  # Executioner
    4251: [f"Physical damage against the {rz('Emperium')} +20%"],  # Elder
    4256: [f"1% chance of getting a {sk('Box of Panting')} when killing {rz('Demihuman')} monsters.",
           f"{sk('Sharp Shooting')} damage +3%"],  # Orc Archer
    4258: ["INT +2", "MaxSP +90"],  # Evil Nymph
    4259: ["DEF +1", "Healing items restore 10% more HP and SP"],  # Wooden Golem
    4260: [f"Enables Level 2 {sk('Chain Action')}.",
           f"If {sk('Chain Action')} is learned at a higher level, that level is used.",
           f"Gunslinger: {sk('Chain Action')} works with any weapon (not only with a Revolver)."],  # Wootan Shooter
    4261: [f"{sk('Holy Light')} damage +10%", f"{sk('Holy Light')} cast time -10%"],  # Wootan Fighter
    4264: [f"5% chance of auto casting Level 5 {sk('Jupitel Thunder')} when attacking physically."],  # Wind Ghost
    4266: ["Healing received +15%", "Healing items restore 15% more HP", combo(sk("Lunatic Card"), "VIT +5")],  # Eclipse
    4268: [f"5% chance of auto casting Level 5 {sk('Sonic Blow')} when attacking physically.",
           combo(sk("Zherlthsh Card"), f"Level 10 {sk('Sonic Blow')} instead")],  # Injustice
    4270: quando_colpito("Poison"),  # Giant Spider
    4271: ["Damage taken from ^33CC00Wind^000000 elemental attacks -10%",
           f"1% chance of getting a {sk('Wind of Verdure')} when killing {rz('Insect')} monsters.",
           f"{sk('Axe Tornado')} damage +10%"],  # Giant Hornet
    4272: ["AGI +2", "Critical +3"],  # Zhu Po Long
    4273: ["ATK +5", f"Physical damage against {rz('Anolian')} +30%"],  # Shell Fish
    4274: sp_kill("Undead"),  # Zombie Master
    4276: ["5% chance each of inflicting ^FF0000Stun^000000, ^FF0000Curse^000000, ^FF0000Silence^000000, "
           "^FF0000Poison^000000 and ^FF0000Bleeding^000000 with melee physical attacks.",
           "1% chance of inflicting ^FF0000Coma^000000 on normal (non-boss) monsters."],  # Lord of the Dead
    4278: ["MDEF +5", "Refine +7 or higher: MDEF +5 more", "Refine +9 or higher: MDEF +3 more"],  # Gibbet
    4280: [f"{sk('Magnus Exorcismus')} cast time -15%"],  # Geographer
    4282: ["FLEE +10"],  # Tengu
    4283: [f"3% chance of auto casting Level 5 {sk('Summon Spirit Sphere')} when attacking physically.",
           "Acolyte classes: 10% chance."],  # Greatest General
    4284: [f"15% chance of auto casting Level 10 {sk('Heal')} on yourself when attacking physically."],  # Chepet
    4285: ["FLEE +10", "Perfect Dodge +10"],  # Choco
    4286: quando_colpito("Confusion"),  # Karakasa
    4287: ["MDEF +8", "Refine +7 or higher: MDEF +15 and DEF +5 instead"],  # Kapha
    4288: ["INT +2", "Refine +9 or higher: MaxSP +200"],  # Carat
    4289: sp_kill("Plant"),  # Caterpillar
    4290: ["MDEF +7", "5% chance of reflecting single-target magic cast on the wearer."],  # Cat O' Nine Tails
    4292: crit("Plant", 7),  # Kobold Archer
    4293: ["LUK +2", f"{sk('Holy Light')} damage +15%", f"{sk('Holy Light')} cast time -10%"],  # Cookie
    4294: [f"Super Novice: {sk('Fire Bolt')}, {sk('Cold Bolt')} and {sk('Lightning Bolt')} damage +15%",
           combo(sk("Lude Card"), "MaxHP +300, MaxSP +60")],  # Quve
    4295: [f"{sk('Envenom')} damage +20%"],  # Kraben
    4296: [f"{sk('Mammonite')} damage +15%", combo(sk("Tarou Card"), "STR +3")],  # Cramp
    4297: crit("Brute", 10),  # Cruiser
    4298: quando_colpito("Confusion"),  # Creamy Fear
    4299: [f"5% chance of auto casting Level 7 {sk('Auto Guard')} on yourself when receiving physical damage."],  # Clock
    4300: quando_colpito("Poison"),  # Chimera
    4301: quando_colpito("Bleeding", 6) + [combo(sk("Mantis Card"), "ATK +20")],  # Killer Mantis
    4303: ["FLEE +10", "STR 80 or higher: ATK +20", "VIT 80 or higher: MaxHP +7%",
           "LUK 80 or higher: Critical +10"],  # Giant Whisper
    4304: ["DEF +2", f"{sk('Shield Charge')} and {sk('Shield Boomerang')} damage +20%",
           f"{sk('Shield Chain')} damage +10%"],  # Tamruan
    4306: ["Perfect Dodge +10", combo(sk("Roda Frog Card"), "FLEE +18")],  # Toad
    4307: sp_kill("Fish"),  # Beetle King
    4308: sp_kill("Formless"),  # Tri Joint
    4310: crit("Demon", 7),  # Panzer Goblin
    4311: [f"{sk('Grand Cross')} cast time -10%"],  # Permeter
    4312: ["ATK +10", "ASPD +2%",
           f"Acolyte classes: Critical +9 against {rz('Undead')} and {rz('Demon')} monsters"],  # Fur Seal
    4313: [f"5% chance of auto casting Level 5 {sk('Quagmire')} on the attacker when receiving physical damage."],  # Punk
    4315: quando_colpito("Stone Curse"),  # Pest
    4316: sp_kill("Angel"),  # False Angel
    4317: ["Critical damage +20%", "Thief classes: Critical +4"],  # Mobster
    4318: [f"5% chance of auto casting Level 10 {sk('Storm Gust')} when attacking physically.",
           "20% chance of ^FF0000Freezing^000000 the target when attacking physically."],  # Stormy Knight
    4319: ["MaxHP +600", f"Refine +9 or higher: {sk('Bash')} damage +30%"],  # Freezer
    4320: [f"10% chance of auto casting Level 4 {sk('Meteor Storm')} when attacking physically."],  # Bloody Knight
    4323: [f"Enables use of Level 1 {sk('Frost Diver')}.", combo(sk("Hatii Card"), f"Level 5 {sk('Frost Diver')}")],  # Hatii Babe
    4325: [f"{sk('Napalm Beat')} damage +5%", "Damage taken from Neutral elemental attacks -15%",
           f"Refine +7 or higher: -20% instead, and damage against {rz('Demihuman')} +5%"],  # Harpy
    4326: [f"+15% Base and Job EXP from {rz('Seal')} monsters (to the player who lands the killing blow)."],  # Sea-Otter
    4327: ["Spell casting cannot be interrupted.", "Cast time +30%", f"{sk('Fire Wall')} damage +20%"],  # Bloody Butterfly
    4328: [f"+30% Base and Job EXP from {rz('Munak')} and {rz('Bongun')} (to the player who lands the killing blow)."],  # Yao Jun
    4329: sp_kill("Demihuman"),  # Phendark
    4332: ["ATK +15", "INT +1"],  # Waste Stove
    4333: ["Damage taken from Neutral elemental attacks -5%"],  # Venomous
    4336: ["Healing items restore 30% more HP", "Immune to ^FF0000Bleeding^000000."],  # Ungoliant
    4339: ["ATK -25", "DEF +10"],  # Mineral
    4344: ["SP consumption of all skills -5%"],  # Anopheles
    4346: ["STR +1 for every 15 points of base INT"],  # Egnigem Cenia
    4347: [f"{sk('Bash')} damage +15%"],  # Armeyer Dinze
    4351: ["Refine +4 or lower: FLEE +20, Perfect Dodge +1", "Refine +5 or higher: FLEE +10",
           "Double Attack chance +30%"],  # Kavach Icarus
    4352: ["MaxHP +10%", "MaxSP +10%", "Restores 50 HP and 10 SP every 10 seconds.",
           f"{sk('Spiral Pierce')} damage +20%"],  # General Egnigem Cenia
    4353: ["Refine +9 or higher: MaxHP +7%"],  # Remover
    4356: [f"Enables use of Level 3 {sk('Cast Cancel')}."],  # Beholder
    4360: [f"{sk('Grimtooth')} damage +25%"],  # Eremes Guile
    4361: ["Whitesmith: ATK +100",
           combo(sk("Hollgrehenn's Hammer"), "9% chance of breaking the target's weapon and armor")],  # MasterSmith
    4369: ["LUK +1 for every 15 points of base AGI"],  # Venatu
    4370: ["VIT +3", "Refine +7 or higher: VIT +3 more", "Refine +9 or higher: VIT +2 more"],  # Dimik
    4371: ["ATK +15"],  # Archdam
    4372: ["Healing skills +50%", "SP consumption of all skills +15%"],  # White Lady
    4373: ["LUK + (refine level - 4)", "Critical + refine level"],  # Green Maiden
    4377: [f"Enables use of Level 10 {sk('Discount')}."],  # Grove
    4378: [f"Monk: {sk('Asura Strike')} damage +5%"],  # Gold Acidus
    4379: ["MaxSP +120", "Healing items restore 10% more SP"],  # Blue Acidus
    4382: [f"{sk('Fire Bolt')}, {sk('Cold Bolt')} and {sk('Lightning Bolt')} damage +7%"],  # Yellow Novus
    4383: [f"{sk('Meteor Storm')} damage +7%"],  # Red Novus
    4385: [f"{sk('Holy Cross')} damage +10%", f"{sk('Holy Cross')} SP cost -10%"],  # Dragon Egg
    4386: ["MDEF -20", "Immune to ^FF0000Freezing^000000.",
           f"10% chance of auto casting Level 4 {sk('Land Protector')} when receiving magic damage."],  # Detardeurus
    4387: ["AGI +1 for every 15 points of base LUK"],  # Ancient Mimic
    4388: ["Healing skills +5%", "Drains 50 SP when the item is unequipped."],  # Death Word
    4390: ["ATK +15", "10% chance of inflicting ^FF0000Bleeding^000000 on the target when attacking physically."],  # Breeze
    4391: ["AGI +4",
           f"0.5% chance of getting a {sk('Fried Sweet Potato')} when killing {rz('Angel')} monsters."],  # Baroness of Retribution
    4393: ["INT +1 for every 15 points of base STR"],  # Mistress of Shelter
    4394: [f"Priest: 10% chance of auto casting Level 5 {sk('Grand Cross')} when attacking physically."],  # Lady Solace
    4395: ["ATK +15", "Critical +7",
           f"5% chance of auto casting Level 3 {sk('Decrease AGI')} when attacking physically."],  # Maero of Thanatos
    4396: ["AGI + (refine level - 4)"],  # Odium of Thanatos
    4398: [f"Magic damage against {rz('Demihuman')} +15%"],  # Dolor of Thanatos
    4400: [f"15% chance of auto casting {sk('Charming Wink')} when receiving physical damage.",
           "Bard and Dancer: 25% chance."],  # Aliza
    4401: ["FLEE +20", "DEF -10"],  # Alicel
    4404: [f"{sk('Grimtooth')} damage +10%"],  # Skogul
    4405: ["Each refine level: +3% chance of reflecting single-target magic cast on the wearer.",
           "Mage classes: MDEF +3"],  # Frus
    4406: ["Magic damage against all monsters +4%"],  # Skeggiold
    4407: ["Physical damage against all monsters +10%",
           f"5% chance of auto casting Level 5 {sk('Dispell')} when attacking physically.",
           "The weapon cannot be destroyed in battle."],  # Randgris
    4417: ["DEF +8"],  # Ice Titan
    4418: [f"10% chance of auto casting Level 4 {sk('Cold Bolt')} when attacking physically."],  # Gazeti
    4420: [f"10% chance each of auto casting Level 1 {sk('Heal')} and Level 1 {sk('Increase AGI')} on yourself when receiving physical damage."],  # Muscipular
    4421: [f"Physical damage against {rz('Demihuman')} +7%"],  # Drosera
    4423: ["HIT +5", "Physical damage against ^0000BBWater^000000 elemental monsters +10%"],  # Galion
    4428: ["When equipped with a Bow:", "HIT +5, Critical +5", f"{sk('Sharp Shooting')} damage +20%"],  # Bow Guardian
    4430: ["ATK +20", "Critical +20", "HIT +20",
           f"1% chance of auto casting Level 2 {sk('Earthquake')} when receiving physical damage."],  # Ifrit
    4431: ["Physical and magic damage against ^FF0000Fire^000000 elemental monsters +10%"],  # Kasa
    4434: [f"{sk('Double Strafe')} damage +5%"],  # Knocker
    4435: [f"Physical and magic damage against {rz('Demihuman')} +3%",
           "Gain 50 HP each time a monster is killed by a melee physical attack.",
           combo(sk("Ragged Zombie Card"), f"physical and magic damage against {rz('Demihuman')} +5% more")],  # Zombie Slaughter
    4436: [f"Critical +5 against {rz('Demihuman')}", f"Physical and magic damage against {rz('Demihuman')} +3%",
           "Small chance (0.1%) of inflicting ^FF0000Bleeding^000000 on yourself when attacking.",
           combo(sk("Zombie Slaughter Card"), f"physical and magic damage against {rz('Demihuman')} +5% more")],  # Ragged Zombie
    4438: ["Mage classes:", "MaxHP +100, MaxSP +100", f"{sk('Thunderstorm')} damage +20%"],  # Banshee
    4444: ["Damage taken from ^CC5500Earth^000000 elemental attacks -20%",
           "Physical damage against ^CC5500Earth^000000 elemental monsters +10%"],  # Draco
    4447: ["Damage taken from Poison elemental attacks -20%",
           "Physical damage against Poison elemental monsters +10%"],  # Centipede
    4448: ["Damage taken from Holy elemental attacks -20%",
           "Physical damage against Holy elemental monsters +10%"],  # Cornus
    4450: ["INT +3", "MATK +20"],  # Banshee Master
    4451: ["MATK +150"],  # Entweihen Crothen
    4452: ["INT +1", "MATK +8"],  # Centipede Larva
}

# Card Set ribilanciati: righe da cambiare nel blocco del set, sulle carte che lo mostrano
TORRE = [('"Def +3"', '"Def +10"')]  # Clock Tower Card Set (db/import/item_combos.yml)
SET_SOSTITUZIONI = {4229: TORRE, 4244: TORRE, 4299: TORRE, 4313: TORRE}
