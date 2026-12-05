"""Project NT: server delle patch per il patcher (rpatchur), al posto di "python -m http.server".

Perche' (02/12/2026): rpatchur scarica fino a 32 patch .thor insieme, senza riprovare: se una connessione si
interrompe butta via tutto ("Failed to download patches ... os error 10054"). Su Radmin, con tante patch
arretrate, succedeva sempre. Qui i file grossi (.thor) si mandano al massimo CONTEMPORANEI alla volta:
le altre richieste restano collegate e aspettano il loro turno (rpatchur non ha timeout).

Perche' il log va in coda (05/12/2026): finche' nella finestra del server c'e' del testo selezionato (per copiarlo),
Windows ferma chi scrive nella console. Prima la riga di log si scriveva dentro la richiesta, quindi i download
restavano fermi ("0 di 1" nel patcher) finche' la selezione non spariva. Ora le richieste mettono le righe in una
coda e le scrive un thread a parte: la finestra puo' restare ferma, i download no.

Uso: python server_patch.py INDIRIZZO PORTA CARTELLA   (lo lancia avvia_server_patch.bat)
"""
import functools
import http.server
import queue
import sys
import threading

CONTEMPORANEI = 2  # download di patch in corso nello stesso momento, per tutti i giocatori insieme
_turno = threading.BoundedSemaphore(CONTEMPORANEI)
_log = queue.Queue()


def _scrivi_log():
    while True:
        riga = _log.get()
        sys.stderr.write(riga)
        sys.stderr.flush()


class Gestore(http.server.SimpleHTTPRequestHandler):
    def log_message(self, formato, *args):
        # come SimpleHTTPRequestHandler, ma senza scrivere qui: la console puo' essere ferma (vedi in cima)
        _log.put("%s - - [%s] %s\n" % (self.address_string(), self.log_date_time_string(), formato % args))

    def copyfile(self, source, outputfile):
        if not self.path.lower().split("?")[0].endswith(".thor"):
            return super().copyfile(source, outputfile)  # pagina, plist, immagini: subito
        with _turno:
            try:
                super().copyfile(source, outputfile)
            except (ConnectionResetError, ConnectionAbortedError, BrokenPipeError):
                # chi scarica ha chiuso la connessione: una riga sola invece del traceback
                self.log_message("download interrotto da chi scaricava: %s", self.path)


class Server(http.server.ThreadingHTTPServer):
    request_queue_size = 128  # rpatchur apre molte connessioni insieme: niente rifiuti per coda piena
    daemon_threads = True

    def handle_error(self, request, client_address):
        # errori di una connessione: anche questi nella coda del log, non scritti qui (vedi in cima)
        import traceback
        _log.put("-" * 40 + f"\nErrore con {client_address}\n{traceback.format_exc()}" + "-" * 40 + "\n")


def main():
    indirizzo, porta, cartella = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    threading.Thread(target=_scrivi_log, daemon=True).start()
    gestore = functools.partial(Gestore, directory=cartella)
    with Server((indirizzo, porta), gestore) as srv:
        print(f"Server delle patch su http://{indirizzo}:{porta}/ (cartella {cartella}), "
              f"{CONTEMPORANEI} download di patch alla volta. Ctrl+C per chiudere.")
        srv.serve_forever()


if __name__ == "__main__":
    main()
