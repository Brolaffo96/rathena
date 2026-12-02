"""Project NT: server delle patch per il patcher (rpatchur), al posto di "python -m http.server".

Perche' (02/12/2026): rpatchur scarica fino a 32 patch .thor insieme, senza riprovare: se una connessione si
interrompe butta via tutto ("Failed to download patches ... os error 10054"). Su Radmin, con tante patch
arretrate, succedeva sempre. Qui i file grossi (.thor) si mandano al massimo CONTEMPORANEI alla volta:
le altre richieste restano collegate e aspettano il loro turno (rpatchur non ha timeout).

Uso: python server_patch.py INDIRIZZO PORTA CARTELLA   (lo lancia avvia_server_patch.bat)
"""
import functools
import http.server
import sys
import threading

CONTEMPORANEI = 2  # download di patch in corso nello stesso momento, per tutti i giocatori insieme
_turno = threading.BoundedSemaphore(CONTEMPORANEI)


class Gestore(http.server.SimpleHTTPRequestHandler):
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


def main():
    indirizzo, porta, cartella = sys.argv[1], int(sys.argv[2]), sys.argv[3]
    gestore = functools.partial(Gestore, directory=cartella)
    with Server((indirizzo, porta), gestore) as srv:
        print(f"Server delle patch su http://{indirizzo}:{porta}/ (cartella {cartella}), "
              f"{CONTEMPORANEI} download di patch alla volta. Ctrl+C per chiudere.")
        srv.serve_forever()


if __name__ == "__main__":
    main()
