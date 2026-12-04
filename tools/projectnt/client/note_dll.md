# Appunti per l'estensione del client (projectnt.dll)

Eseguibile `2022-04-06_Ragexe_1648707856`. Indirizzi in memoria (base 0x400000), trovati il 04/12/2026.

## Come si trovano le classi: RTTI

L'eseguibile ha ancora i nomi delle classi (RTTI di Visual C++), per esempio `.?AVUISkillListWnd@@`.
Dal nome si arriva alla vtable: stringa - 8 = TypeDescriptor; il "CompleteObjectLocator" lo punta a +12;
la vtable e' subito dopo il puntatore al CompleteObjectLocator.

| Classe | vtable | Note |
| --- | --- | --- |
| CGameMode | 0xd3246c | SendMsg = metodo 6 (0x789f10), switch sui messaggi con tabella a 0x794b2c |
| UIWindowMgr | 0xd27a48 | oggetto globale a 0xee87c8 |
| UISkillListWnd | 0xd25e5c | finestra vecchia delle skill (costruttore 0x5fd790), non usata |
| UINewSkillListWnd | 0xd7a268 | finestra delle skill vera (id 0x25) |

## Finestre (UIWindowMgr a 0xee87c8)

- `0x6349a0` MakeWindow(id), thiscall, ret 4: crea la finestra (o mostra quella che c'e'). Switch: id -> byte a
  0x63cc00 -> tabella 0x63c860.
- `0x62b6c0` DeleteWindow(id), thiscall, ret 4: distrugge la finestra. Switch: id -> byte a 0x62daac ->
  tabella 0x62d7cc. (Gia' usata dal mercato per chiudere le finestre 0xae/0xaf.)
- **Finestra delle skill del client 2022 (Alt+S): UINewSkillListWnd** (vtable 0xd7a268, costruttore 0xafae30,
  0x294 byte), id 0x25, puntatore in [gestore + 0x2ac]. DeleteWindow(0x25) chiude anche la 0x2e.
- Finestre vecchie delle skill (UISkillListWnd, non usate): id 0x72 (puntatore in [gestore + 0x388]) e id 0x7e ([+ 0x390], insieme a [+ 0x8d4] = 1).
- `UIWindow::SetShow` (vtable + 0x34, 0x5116b0) scrive solo [finestra + 0x28] (visibile).

## Sessione (CSession a 0x1133c50)

- `0x899b50` SetJob(classe), thiscall, ret 4. Classe in [sessione + 0x15cc]. Chiama 0x869980 ("e' una quarta
  classe?") per la classe vecchia e la nuova: solo se cambia manda il messaggio 0x144 a CGameMode
  (interfaccia delle quarte classi, non le schede delle skill).
- `0x8539e0` GetJob.

## Moduli della DLL

- `schede_skill.cpp`: aggancia SetJob; se la classe cambia, DeleteWindow + MakeWindow della finestra delle skill.
