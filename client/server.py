#!/usr/bin/env python3
"""Simple HTTP server for Pulse client that opens the login page.

Usage:
    python3 serve.py     # listens on port 50502 by default
    PORT=8000 python3 serve.py

The script changes into the `client/web` directory and serves files from
there; it then opens the default browser at the authorization URL.
"""
import http.server
import socketserver
import webbrowser
import os
import sys

port = int(os.environ.get('PORT', '50502'))
webdir = os.path.join(os.path.dirname(__file__), 'web')
if not os.path.isdir(webdir):
    sys.exit(f"Client web directory not found: {webdir}")

os.chdir(webdir)

handler = http.server.SimpleHTTPRequestHandler
try:
    with socketserver.TCPServer(("", port), handler) as httpd:
        url = f'http://localhost:{port}/authorisation/authorisation.html'
        print(f"Serving {webdir} at {url}")
        try:
            webbrowser.open(url)
        except Exception:
            print("Failed to open browser automatically")
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            print("Shutting down server")
except OSError as exc:
    sys.exit(f"Error: could not bind to port {port}: {exc}\n" \
             "Is another process already listening?\n" \
             "Use PORT environment variable to choose a different port.")
