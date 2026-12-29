# curl.o

The secure connection of the Workshop to GameBanana: libcurl 8.7.1 with Mbed TLS 2.28.8, zlib 1.3.1 and Brotli, the libraries of
devkitPro's Wii U packages, linked into one file so that none of their names can meet a name of the game. It has no game code in it.

`port/src/ws_ca.h` has the certificates that GameBanana is checked with, out of Mozilla's list (https://curl.se/ca/cacert.pem).

The licences are next to this file: `LICENSE-curl`, `LICENSE-mbedtls`, `LICENSE-zlib`, `LICENSE-Brotli` and `LICENSE-Mozilla-CA`.
