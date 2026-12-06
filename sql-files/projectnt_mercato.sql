-- Project NT: mercato (src/custom/projectnt_mercato.cpp)
-- Tabelle dei negozi tenuti dai cloni. Da eseguire una volta nel database `ragnarok`
-- (HeidiSQL, collegati come root: l'utente ragnarok non puo' creare tabelle).

-- Negozi aperti
CREATE TABLE IF NOT EXISTS `pnt_mercato` (
  `id` int(11) unsigned NOT NULL AUTO_INCREMENT,
  `account_id` int(11) unsigned NOT NULL,
  `char_id` int(11) unsigned NOT NULL,
  `nome` varchar(30) NOT NULL,
  `titolo` varchar(80) NOT NULL,
  `map` varchar(20) NOT NULL,
  `x` smallint(5) NOT NULL,
  `y` smallint(5) NOT NULL,
  `dir` tinyint(3) NOT NULL DEFAULT 0,
  `aspetto` varchar(255) NOT NULL DEFAULT '',
  `scade` int(11) unsigned NOT NULL,
  PRIMARY KEY (`id`),
  KEY `account_id` (`account_id`)
) ENGINE=InnoDB;

-- Oggetti in vendita (slot = posizione nella lista del negozio)
CREATE TABLE IF NOT EXISTS `pnt_mercato_oggetti` (
  `negozio_id` int(11) unsigned NOT NULL,
  `slot` tinyint(3) unsigned NOT NULL,
  `prezzo` int(11) unsigned NOT NULL,
  `nameid` int(10) unsigned NOT NULL,
  `amount` int(11) NOT NULL,
  `refine` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `attribute` tinyint(4) unsigned NOT NULL DEFAULT 0,
  `identify` tinyint(1) NOT NULL DEFAULT 1,
  `card0` int(10) unsigned NOT NULL DEFAULT 0,
  `card1` int(10) unsigned NOT NULL DEFAULT 0,
  `card2` int(10) unsigned NOT NULL DEFAULT 0,
  `card3` int(10) unsigned NOT NULL DEFAULT 0,
  `option_id0` smallint(5) NOT NULL DEFAULT 0,
  `option_val0` smallint(5) NOT NULL DEFAULT 0,
  `option_parm0` tinyint(3) NOT NULL DEFAULT 0,
  `option_id1` smallint(5) NOT NULL DEFAULT 0,
  `option_val1` smallint(5) NOT NULL DEFAULT 0,
  `option_parm1` tinyint(3) NOT NULL DEFAULT 0,
  `option_id2` smallint(5) NOT NULL DEFAULT 0,
  `option_val2` smallint(5) NOT NULL DEFAULT 0,
  `option_parm2` tinyint(3) NOT NULL DEFAULT 0,
  `option_id3` smallint(5) NOT NULL DEFAULT 0,
  `option_val3` smallint(5) NOT NULL DEFAULT 0,
  `option_parm3` tinyint(3) NOT NULL DEFAULT 0,
  `option_id4` smallint(5) NOT NULL DEFAULT 0,
  `option_val4` smallint(5) NOT NULL DEFAULT 0,
  `option_parm4` tinyint(3) NOT NULL DEFAULT 0,
  `expire_time` int(11) unsigned NOT NULL DEFAULT 0,
  `bound` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `unique_id` bigint(20) unsigned NOT NULL DEFAULT 0,
  `enchantgrade` tinyint(3) unsigned NOT NULL DEFAULT 0,
  PRIMARY KEY (`negozio_id`, `slot`)
) ENGINE=InnoDB;

-- Ultimo negozio chiuso di ogni personaggio (per riaprirlo in fretta con gli stessi prezzi)
CREATE TABLE IF NOT EXISTS `pnt_mercato_ultimo` (
  `char_id` int(11) unsigned NOT NULL,
  `slot` tinyint(3) unsigned NOT NULL,
  `titolo` varchar(80) NOT NULL DEFAULT '',
  `prezzo` int(11) unsigned NOT NULL,
  `nameid` int(10) unsigned NOT NULL,
  `amount` int(11) NOT NULL,
  `refine` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `attribute` tinyint(4) unsigned NOT NULL DEFAULT 0,
  `identify` tinyint(1) NOT NULL DEFAULT 1,
  `card0` int(10) unsigned NOT NULL DEFAULT 0,
  `card1` int(10) unsigned NOT NULL DEFAULT 0,
  `card2` int(10) unsigned NOT NULL DEFAULT 0,
  `card3` int(10) unsigned NOT NULL DEFAULT 0,
  `option_id0` smallint(5) NOT NULL DEFAULT 0,
  `option_val0` smallint(5) NOT NULL DEFAULT 0,
  `option_parm0` tinyint(3) NOT NULL DEFAULT 0,
  `option_id1` smallint(5) NOT NULL DEFAULT 0,
  `option_val1` smallint(5) NOT NULL DEFAULT 0,
  `option_parm1` tinyint(3) NOT NULL DEFAULT 0,
  `option_id2` smallint(5) NOT NULL DEFAULT 0,
  `option_val2` smallint(5) NOT NULL DEFAULT 0,
  `option_parm2` tinyint(3) NOT NULL DEFAULT 0,
  `option_id3` smallint(5) NOT NULL DEFAULT 0,
  `option_val3` smallint(5) NOT NULL DEFAULT 0,
  `option_parm3` tinyint(3) NOT NULL DEFAULT 0,
  `option_id4` smallint(5) NOT NULL DEFAULT 0,
  `option_val4` smallint(5) NOT NULL DEFAULT 0,
  `option_parm4` tinyint(3) NOT NULL DEFAULT 0,
  `expire_time` int(11) unsigned NOT NULL DEFAULT 0,
  `bound` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `unique_id` bigint(20) unsigned NOT NULL DEFAULT 0,
  `enchantgrade` tinyint(3) unsigned NOT NULL DEFAULT 0,
  PRIMARY KEY (`char_id`, `slot`)
) ENGINE=InnoDB;

-- Zeny delle vendite per account offline: vanno in banca al prossimo login
CREATE TABLE IF NOT EXISTS `pnt_mercato_accrediti` (
  `id` int(11) unsigned NOT NULL AUTO_INCREMENT,
  `account_id` int(11) unsigned NOT NULL,
  `zeny` bigint(20) NOT NULL,
  PRIMARY KEY (`id`),
  KEY `account_id` (`account_id`)
) ENGINE=InnoDB;

-- Vendite dei negozi (03/12/2026), per @pricecheck: prezzo medio degli ultimi 7 giorni.
-- Le righe piu' vecchie di 30 giorni si cancellano all'avvio del map-server.
CREATE TABLE IF NOT EXISTS `pnt_mercato_vendite` (
  `id` bigint(20) unsigned NOT NULL AUTO_INCREMENT,
  `nameid` int(10) unsigned NOT NULL,
  `refine` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `carte` tinyint(3) unsigned NOT NULL DEFAULT 0, -- carte incastonate (05/12/2026)
  `amount` int(11) NOT NULL,
  `prezzo` int(11) unsigned NOT NULL,
  `data` int(11) unsigned NOT NULL,
  PRIMARY KEY (`id`),
  KEY `nameid_data` (`nameid`, `data`)
) ENGINE=InnoDB;
-- Tabella creata prima del 05/12/2026: aggiungere la colonna a mano con root (l'utente del server non ha ALTER):
-- ALTER TABLE `pnt_mercato_vendite` ADD COLUMN `carte` tinyint(3) unsigned NOT NULL DEFAULT 0 AFTER `refine`;

-- Buying store dei cloni (04/12/2026): zeny rimasti per comprare (tolti al personaggio all'apertura).
-- Un negozio con una riga qui e' un buying store; i suoi oggetti in pnt_mercato_oggetti sono quelli che compra
-- (amount = quanti ne vuole ancora).
CREATE TABLE IF NOT EXISTS `pnt_mercato_acquisti` (
  `negozio_id` int(11) unsigned NOT NULL,
  `budget` bigint(20) NOT NULL,
  PRIMARY KEY (`negozio_id`)
) ENGINE=InnoDB;

-- Preferiti del catalogo (05/12/2026): al massimo 20 per account. refine 255 = oggetto non raffinabile.
-- soglia: per gli avvisi di prezzo (fase 3, mail quando qualcuno lo mette in vendita sotto quel prezzo), 0 = nessuno.
CREATE TABLE IF NOT EXISTS `pnt_mercato_preferiti` (
  `account_id` int(11) unsigned NOT NULL,
  `nameid` int(10) unsigned NOT NULL,
  `refine` tinyint(3) unsigned NOT NULL DEFAULT 255,
  `soglia` int(11) unsigned NOT NULL DEFAULT 0,
  `aggiunto` int(11) unsigned NOT NULL DEFAULT 0,
  PRIMARY KEY (`account_id`, `nameid`, `refine`),
  KEY `nameid` (`nameid`)
) ENGINE=InnoDB;

-- Registro delle vendite per i GM (06/12/2026, @marketlog): una riga per oggetto venduto o comprato nei negozi dei
-- cloni. tipo 0 = comprato da un negozio, 1 = venduto a un buying store. remoto 1 = dal catalogo, da un'altra mappa
-- (da_mappa). fee e tassa sono quelle di tutta la transazione e stanno solo sulla prima riga della `transazione`.
-- Non si cancella da solo: e' lo storico per controllare truffe e duplicazioni.
CREATE TABLE IF NOT EXISTS `pnt_mercato_registro` (
  `id` bigint(20) unsigned NOT NULL AUTO_INCREMENT,
  `data` int(11) unsigned NOT NULL,
  `transazione` bigint(20) unsigned NOT NULL,
  `tipo` tinyint(3) unsigned NOT NULL,
  `negozio_id` int(11) unsigned NOT NULL,
  `negozio_mappa` varchar(16) NOT NULL DEFAULT '',
  `remoto` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `da_mappa` varchar(16) NOT NULL DEFAULT '',
  `venditore_account` int(11) unsigned NOT NULL,
  `venditore_char` int(11) unsigned NOT NULL,
  `venditore_nome` varchar(48) NOT NULL DEFAULT '',
  `compratore_account` int(11) unsigned NOT NULL,
  `compratore_char` int(11) unsigned NOT NULL,
  `compratore_nome` varchar(48) NOT NULL DEFAULT '',
  `nameid` int(10) unsigned NOT NULL,
  `refine` tinyint(3) unsigned NOT NULL DEFAULT 0,
  `card0` int(10) unsigned NOT NULL DEFAULT 0,
  `card1` int(10) unsigned NOT NULL DEFAULT 0,
  `card2` int(10) unsigned NOT NULL DEFAULT 0,
  `card3` int(10) unsigned NOT NULL DEFAULT 0,
  `unique_id` bigint(20) unsigned NOT NULL DEFAULT 0,
  `amount` int(11) NOT NULL,
  `prezzo` int(11) unsigned NOT NULL,
  `fee` bigint(20) NOT NULL DEFAULT 0,
  `tassa` bigint(20) NOT NULL DEFAULT 0,
  PRIMARY KEY (`id`),
  KEY `data` (`data`),
  KEY `venditore_nome` (`venditore_nome`),
  KEY `compratore_nome` (`compratore_nome`),
  KEY `nameid` (`nameid`)
) ENGINE=InnoDB;
