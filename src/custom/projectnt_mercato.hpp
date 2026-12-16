// Project NT: mercato (negozi dei giocatori tenuti da un clone).
//
// Quando un mercante apre un negozio con Vending, al suo posto resta un "clone": un NPC con il suo aspetto che vende
// per lui fino a 24 ore. Il giocatore e' subito libero di muoversi, anche di uscire dal gioco.
// - dopo la finestra del Vending il giocatore sceglie la cella del negozio (cursore a terra);
// - gli oggetti escono dal carrello e restano nel database (tabelle pnt_mercato*), cosi' il negozio sopravvive al
//   logout e al riavvio del server;
// - ogni vendita: zeny (meno la tassa) nella banca dell'account, mail al personaggio;
// - chiusura (24 ore, negozio vuoto o clic del proprietario sul clone): gli oggetti rimasti tornano per mail;
// - impostazioni projectnt_mercato_* in conf/import/battle_conf.txt.
// Buying store (04/12/2026): stesso schema, il clone compra. Il limite di zeny esce subito dal personaggio e resta
// nel negozio (tabella pnt_mercato_acquisti); a ogni vendita gli oggetti arrivano per mail al compratore e gli zeny
// al venditore; alla chiusura gli zeny avanzati vanno in banca. Un negozio di vendita + uno di acquisto per account.
// Il codice nei file originali e' segnato con "Project NT: mercato".
#pragma once

#include "common/cbasetypes.hpp"
#include "common/mmo.hpp"

class map_session_data;
struct npc_data;
struct s_search_store_search;
struct PACKET_CZ_REQ_OPEN_BUYING_STORE_sub;
struct PACKET_CZ_REQ_TRADE_BUYING_STORE_sub;

namespace projectnt::mercato {
	bool attivo();
	// All'avvio (dopo la connessione al char-server): crea le tabelle e rimette i negozi salvati.
	void init();
	// Dopo @reloadscript: i cloni sono stati tolti con gli altri NPC, si rimettono.
	void dopo_reload();

	// Vending (o Open Buying Store, acquisto = true) usato: false (con messaggio) se l'account ha gia' tutti i
	// negozi permessi di quel tipo.
	bool puo_aprire(map_session_data& sd, bool acquisto = false);
	// Finestra del Vending confermata (al posto di vending_openvending). Restituisce il codice di vending_openvending.
	int8 apri_vendita(map_session_data& sd, const char* titolo, const uint8* data, int32 count);
	// Finestra del buying store confermata (al posto di buyingstore_create, stessi codici). result 0 = annullata.
	int8 apri_acquisto(map_session_data& sd, int32 zenylimit, uint8 result, const char* titolo, const PACKET_CZ_REQ_OPEN_BUYING_STORE_sub* lista, uint32 count);
	// Un giocatore vende al buying store di un clone: true se account_id e' un clone (e l'ha gestita).
	bool vendi(map_session_data& sd, uint32 account_id, uint32 store_id, const PACKET_CZ_REQ_TRADE_BUYING_STORE_sub* lista, uint32 count);
	// Skill a terra: true se era la scelta della cella del negozio (e l'ha gestita).
	bool scegli_cella(map_session_data& sd, uint16 skill_id, int16 x, int16 y);
	// Il giocatore cammina: se sta scegliendo la cella del negozio, il cursore a terra torna (dopo un attimo).
	void passo(map_session_data& sd);
	// true se id e' un clone: al client si presenta come un giocatore (insegna all'altezza giusta).
	bool e_clone(int32 id);
	// Richiesta della lista o acquisto su un clone: true se id e' un clone (e l'ha gestita).
	// Il proprietario che clicca la sua insegna riceve il menu del clone (chiusura).
	bool lista(map_session_data& sd, int32 id);
	// Lista degli oggetti, senza il menu del proprietario (comando di script pnt_negozio_apri).
	void mostra_lista(map_session_data& sd, int32 id);
	bool compra(map_session_data& sd, int32 id, int32 uid, const uint8* data, int32 count);
	// Un giocatore vede arrivare un NPC: se e' un clone gli manda l'insegna.
	void mostra_insegna(map_session_data& sd, npc_data& nd);
	// Interface > Hide shop signs (projectnt_insegne.hpp): account del proprietario del clone (0 = non e' un clone) e
	// insegna del clone tolta (mostra = false) o rimandata a un solo giocatore.
	uint32 proprietario(int32 npc_id);
	void insegna_per(map_session_data& sd, npc_data& nd, bool mostra);
	// Al login: accrediti arrivati mentre l'account era offline.
	void accrediti_login(map_session_data& sd);
	// Mail (RODEX): gli oggetti si ritirano e si allegano solo in citta' (mapflag town), cosi' le mail (e gli acquisti
	// a distanza, che arrivano per mail) non riempiono ne' svuotano l'inventario di chi caccia. Lettura e zeny ovunque.
	// false (con messaggio) fuori citta'. Chiamata da clif_parse_Mail_getattach e clif_parse_Mail_setattach.
	bool mail_oggetti_ok(map_session_data& sd, bool ritiro);

	// Comandi di script (NPC PNT_Negozio, npc/custom/projectnt/mercato.txt).
	int32 secondi_rimasti(map_session_data& sd, int32 npc_id); // -1 se il clone non e' del giocatore
	bool chiudi_dal_proprietario(map_session_data& sd, int32 npc_id);
	// -1 se il clone non e' del giocatore, 0 negozio aperto, 1 in modifica, 2 buying store.
	int32 stato_negozio(map_session_data& sd, int32 npc_id);
	// "Edit the shop": oggetti nel carrello, negozio fermo, finestra del Vending (subito dopo la fine dello script).
	bool modifica_dal_proprietario(map_session_data& sd, int32 npc_id);
	// Cancel nella finestra del Vending: annulla la scelta della cella e, se il negozio era in modifica, lo rimette
	// com'era (oggetti e prezzi di prima).
	void annulla_modifica(map_session_data& sd);
	// Catalogo (ricerca universale degli shop, searchstore.cpp). cerca: aggiunge i negozi dei cloni ai risultati,
	// in ordine casuale. clic: true se il risultato era di un clone (X sulla minimappa, lista a distanza).
	// chat = false e massimo_dll: ricerca della finestra della DLL (niente messaggi in chat, piu' risultati).
	// extra: filtri del catalogo della DLL che la ricerca di Gravity non ha, applicati prima del limite dei risultati.
	struct s_cerca_extra {
		uint8 raff_min = 0, raff_max = 255; // raffinamento accettato
		uint8 modo_carte = 0;                // 0 tutto, 1 con almeno una carta, 2 con almeno uno slot libero
		int16 mappa = -1;                    // solo i negozi di questa mappa (-1 = ovunque)
	};
	void cerca(map_session_data& sd, const s_search_store_search& s, bool acquisto, bool chat = true, size_t massimo_dll = 0,
		const s_cerca_extra* extra = nullptr);
	bool clic(map_session_data& sd, uint32 account_id, int32 store_id, t_itemid nameid);
	// @pricecheck <nome o id>: prezzo mediano ("usual price") dei negozi aperti e delle vendite degli ultimi 7 giorni.
	void controlla_prezzo(map_session_data& sd, const char* testo);
	// @marketlog [nome del personaggio | id dell'oggetto] [quante]: ultime vendite del registro (GM).
	void registro(map_session_data& sd, const char* testo);
	// @market [nome o id] e NPC Market Catalog (pnt_catalogo): apre il catalogo; con un testo cerca subito gli oggetti
	// il cui nome lo contiene (senza maiuscole e spazi: "redpot" trova Red Potion) o con quell'id.
	bool apri_catalogo(map_session_data& sd, const char* testo);
	// Ricerca rifiutata dal catalogo: secondi > 0 = troppo presto, 0 = ricerche finite. Messaggio in chat.
	void ricerca_rifiutata(map_session_data& sd, int32 secondi);
	// @provanegozi <quanti>: negozi finti solo in memoria per provare il catalogo; 0 li toglie. Quanti creati/tolti.
	int32 prova_negozi(map_session_data& sd, int32 quanti);
	// @provavendite <giorni>: vendite finte nello storico nei giorni prima di oggi; 0 svuota tutto lo storico.
	// Quante vendite scritte, -1 se la tabella manca o il database da' errore.
	int32 prova_vendite(int32 giorni);
	// Ricerche per ogni apertura del catalogo (projectnt_mercato_ricerche).
	int32 ricerche_catalogo();

	// @provacelle <da> <a>: mostra gli effetti a terra da..a in fila, per scegliere il verde e il rosso delle celle.
	// Pacchetto della finestra del catalogo della DLL (projectnt_dll.hpp, tipi CZ_CAT_*).
	void catalogo_dll(map_session_data& sd, uint16 tipo, const uint8* dati, int32 n);
	void prova_celle(map_session_data& sd, int32 da, int32 a);
}
