-- Project NT: liste delle impostazioni dell'account (finestra Project NT Settings della DLL).
-- Da eseguire una volta nel database `ragnarok` con HeidiSQL, come root.
-- Le voci semplici dell'account non stanno qui: sono variabili #PNTI_<chiave> (tabella acc_reg_num di rAthena).

CREATE TABLE IF NOT EXISTS `pnt_impostazioni_liste` (
  `id` int(10) unsigned NOT NULL AUTO_INCREMENT,
  `account_id` int(11) unsigned NOT NULL,
  `chiave` varchar(24) NOT NULL,
  `valore` varchar(32) NOT NULL,
  PRIMARY KEY (`id`),
  UNIQUE KEY `voce` (`account_id`, `chiave`, `valore`)
) ENGINE=MyISAM;
