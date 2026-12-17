# Smaller Windows build (OPENSSL_SMALL=1)

The Windows exe is about 6 MB (64 bit) / 5 MB (32 bit). More than 5 MB of it
is OpenSSL: mailsend itself is about 110 KB. A complete OpenSSL 3.5 contains
many algorithms and protocols that a mail client never uses.

`scripts/mk_mingw.sh` can now build a small OpenSSL with only what mailsend
needs:

```
OPENSSL_SMALL=1 scripts/mk_mingw.sh ~/mingw-work        # 64 bit
OPENSSL_SMALL=1 scripts/mk_mingw.sh -32 ~/mingw-work    # 32 bit
```

The small OpenSSL is installed in `openssl-win64-small` / `openssl-win32-small`
of the work directory, so it does not mix with a complete one. Without
`OPENSSL_SMALL` nothing changes.

## Size

Measured with the MinGW-w64 GCC 13 cross compiler (Debian), OpenSSL 3.5.9:

| Build | 64 bit | 32 bit |
|-------|--------|--------|
| complete OpenSSL (before) | 6.04 MB | 5.38 MB |
| complete OpenSSL, with `--gc-sections` | 6.00 MB | |
| `OPENSSL_SMALL=1` | 3.95 MB | 3.04 MB |
| `OPENSSL_SMALL=1` with the S/MIME patch (CMS, 3DES) | 4.14 MB | 3.23 MB |

Zipped, the 64 bit exe is about 1.5 MB instead of 2.3 MB.

## What stays, what is left out

Stays (everything mailsend uses):

* TLS 1.2 and TLS 1.3
* AES-GCM/CBC with AES-NI, ChaCha20-Poly1305
* RSA, ECDSA, Ed25519, X25519, ECDH/DH, ML-KEM (the hybrid key exchange
  X25519MLKEM768 that OpenSSL 3.5 offers by default)
* SHA-1, SHA-2, SHA-3, HMAC, MD5 (for AUTH CRAM-MD5)
* certificate verification, `-cafile`, the Windows certificate store
* CMS and 3DES for S/MIME signing (`-smime-sign`, see [smime.md](smime.md);
  3DES is needed for PFX files exported by older Windows versions). This
  adds about 170 KB.
* the default provider, error strings

Left out:

* old or rarely used ciphers and hashes: RC2, RC4, RC5, IDEA,
  SEED, Blowfish, CAST, Camellia, ARIA, SM2/SM3/SM4, GOST, Whirlpool, MDC2,
  RIPEMD-160, BLAKE2, SipHash
* DSA, binary elliptic curves, ML-DSA and SLH-DSA signatures (not used by
  TLS servers)
* protocols mailsend does not use: SSLv3, DTLS, QUIC, SRTP, SCTP, PSK, SRP
* OCSP, CMP, timestamps, certificate transparency, HTTP client
* engines, loadable modules, the legacy provider, compression, scrypt,
  Argon2, the console UI

`-Os` and function sections let the linker drop unused code; `Makefile.mingw`
now links with `-Wl,--gc-sections` (this does no harm with a complete OpenSSL
either).

## Compatibility with Windows versions

The exe does not get new requirements from the small OpenSSL: the imported
Windows functions are the same as with a complete OpenSSL (SRW locks and
condition variables, available since Windows Vista / 7; nothing that needs
Windows 8 or later).

What matters for older Windows versions is the C runtime of the MinGW
toolchain:

* **UCRT** (e.g. Homebrew mingw-w64 on macOS, MSYS2 UCRT64): the exe imports
  `api-ms-win-crt-*.dll`. That is part of Windows 10 and 11. Windows 7 SP1
  and 8.1 need the "Update for Universal C Runtime" (KB2999226), which is
  usually installed by Windows Update; without it the exe does not start.
* **MSVCRT** (e.g. Debian/Ubuntu `gcc-mingw-w64`, MSYS2 MINGW64): the exe
  imports `msvcrt.dll`, which every Windows version has.

`objdump -p CCMailSend.exe | grep "DLL Name"` shows which one an exe uses.

## How to test

```
# build both and compare
scripts/mk_mingw.sh ~/mingw-work && mv CCMailSend.exe CCMailSend-full.exe
OPENSSL_SMALL=1 scripts/mk_mingw.sh ~/mingw-work
ls -l CCMailSend-full.exe CCMailSend.exe

# the small OpenSSL really is small
grep -c OPENSSL_NO_RC4 ~/mingw-work/openssl-win64-small/include/openssl/configuration.h  # 2

# on Windows: TLS, STARTTLS, Windows certificate store, CRAM-MD5
CCMailSend.exe -info -ssl -smtp smtp.gmail.com -port 465
CCMailSend.exe -info -starttls -smtp smtp.office365.com -port 587
CCMailSend.exe -smtp <server> -port 587 -starttls -auth-cram-md5 -user ... -pass ... \
             -f ... -t ... -sub test -M hello
```

The same OpenSSL options built for Linux pass `scripts/tls-test/run_tests.sh`
(33 of 33).

---
Contributed by Markus Debus, CITRO Computer, created with the help of the AI
assistant Claude (Anthropic).
