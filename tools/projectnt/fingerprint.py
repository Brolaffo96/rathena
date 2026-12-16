"""Calcola l'hash Git del diff binario completo rispetto a HEAD.

Esegue ``git diff --binary --full-index --no-ext-diff --no-textconv HEAD``
e passa i byte grezzi a ``git hash-object --stdin``, senza convertire testo
o fine riga. Stampa solo l'hash; con ``--expect`` esce con codice 1 se
l'hash atteso non coincide.
"""
import argparse
import os
import subprocess
import sys

DIFF_ARGS = [
    "git", "diff", "--binary", "--full-index",
    "--no-ext-diff", "--no-textconv", "HEAD",
]
HASH_ARGS = ["git", "hash-object", "--stdin"]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", nargs="?", default=os.getcwd(),
                        help="directory radice del repository (default: cwd)")
    parser.add_argument("--expect", default=None,
                        help="hash atteso; esce con 1 se non coincide")
    args = parser.parse_args(argv)

    try:
        diff = subprocess.check_output(DIFF_ARGS, cwd=args.root)
        digest = subprocess.check_output(HASH_ARGS, input=diff, cwd=args.root)
    except (subprocess.CalledProcessError, OSError) as exc:
        print(f"errore: {exc}", file=sys.stderr)
        return 2

    fingerprint = digest.decode("ascii").strip()
    print(fingerprint)
    if args.expect is not None and fingerprint != args.expect.strip():
        print(
            f"mismatch: atteso {args.expect.strip()}, ottenuto {fingerprint}",
            file=sys.stderr,
        )
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
