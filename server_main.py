"""Start des lokalen Dactyl-Servers (Port, Datenverzeichnis, Hauptschleife)."""

import os
import socketserver
import sys
import server_paths
from server_http import ConfiguratorHandler


def main() -> None:
    os.makedirs(server_paths.DATA_DIR, exist_ok=True)
    os.chdir(server_paths.DIRECTORY)
    # Allow port reuse
    socketserver.TCPServer.allow_reuse_address = True
    with socketserver.TCPServer(("127.0.0.1", server_paths.PORT), ConfiguratorHandler) as httpd:
        url = f"http://localhost:{server_paths.PORT}"
        print("=" * 60)
        print("  Dactyl Keyboard Configurator Server (with Save & Flash API)")
        print(f"  Web-App läuft unter: {url}")
        print("  (Drücke Strg+C zum Beenden)")
        print("=" * 60)
        sys.stdout.flush()
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            print("\nServer beendet.")
