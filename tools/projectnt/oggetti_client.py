"""Project NT: oggetti normali (non carte) cambiati, come li deve mostrare il client.

crea_patch_client.py (tramite carte_evolved.voci_client) li mette in tbl_override di SystemEN/itemInfo_C.lua:
la voce della traduzione con le righe dell'effetto ("descr", tutto quello che sta prima di "Class:") e,
se c'e', il nuovo numero di slot ("slot"). I valori devono coincidere con db/import/item_db.yml.
"""

_LONG_BARREL = ["A sniping rifle with a lengthened barrel for improved accuracy.",
                "HIT +10", "CRIT +20", "ASPD -3%",
                "10% chance of autocasting Level 5 Tracking when attacking physically."]

OGGETTI = {
    # 02/12/2026: Tracking automatico dal 2% al 10%; la versione con slot passa a 2 slot
    13163: {"descr": _LONG_BARREL},
    13164: {"descr": _LONG_BARREL, "slot": 2},
}
