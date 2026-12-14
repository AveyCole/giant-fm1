# Giant FM-1 browser preview

The gh-pages branch contains the source for the desktop and mobile browser solo preview. The GitHub Pages root is docs. Emscripten 4.0.21 and Bash are required. From the repository root run bash browser-port/build.sh. The overlay in browser-port/src contains the adapted renderer, firmware loader, controls, instrument code and room assets shared with the native game. The web client and worklet sources are in docs. Serve docs over HTTPS or localhost. The service worker sets isolation headers for the game document and workers only in this directory.

The native game uses dynamically loaded cartridges. The browser build links Faded Signal 3.8 directly and uses an AudioWorklet with a dedicated mixer thread. Network rooms, the shared PC, system firmware downloads and headset tracking require the native app. Settings are local to the browser. See docs/credits.html for licenses.
