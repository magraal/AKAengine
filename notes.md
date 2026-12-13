# GraalOnline Era — startup / asset-loading recon notes

Scope: the extracted `Graalonline Era/` folder (`Era.exe`, `SDL2.dll`,
`SDL2_mixer.dll`, `libwinpthread-1.dll`, `steam_api64.dll`, `manifest.json`,
`launch.cmd`, `StreamingAssets.zip` / `StreamingAssets/`, plus the Linux
`Era` ELF and `lib/*.so`). Tools: `pefile`, `rz-bin`/`rizin`, `readelf`,
`strings`, and small Python scanners for PE/ELF headers, section entropy,
PLT/GOT mapping, RIP-relative string xrefs, and `E8 rel32` call targets.

> Key caveat up front: **Era.exe is Themida-protected.** Its real code
> (`WinMain`/`main`, SDL setup, Steam init, asset loaders) is compressed in
> the file and only exists in memory after the boot stub unpacks it. The
> exact Windows initialization order therefore **cannot** be read from the
> static file; §2 gives the stub chain and the dump point needed to get it.
> §3–§4 recover the same logical flow from the unprotected Linux `Era` ELF,
> which is the same custom engine (same `Quattro Play` title, same
> `StreamingAssets.zip` gate, same SDL/mixer/Steam/socket usage).

`manifest.json`: engine `v7`, product `era`, platform `windows`, x86_64,
build `RELEASE`, `steam: true`, `app_id: 2358050`,
`launch_arguments: ["--game=era"]`, `assets_format: "zip"`, codesigned
`Era.exe`. `launch.cmd`: `cd /d "%~dp0"` then `"Era.exe" --game=era %*`.
`launch.sh`: `exec ./Era --game=era "$@"`.

---

## 1. Era.exe PE facts

| Item | Value |
|---|---|
| Format | PE32+ (0x20b), x86-64, GUI subsystem (2), stripped, Linker 2.38 |
| ImageBase | `0x140000000` |
| AddressOfEntryPoint | RVA `0x1d18058` → VA `0x141d18058`, file offset `0x583658` (`.boot`) |
| SizeOfImage / file size | `0x20e2000` / 9,757,464 bytes (+ Authenticode cert at `0x94be10`, size `0x2508`) |
| DllCharacteristics | `0x160` (HIGH_ENTROPY_VA \| DYNAMIC_BASE \| NX_COMPAT) |
| Data directories present | EXPORT `0x1671000`, IMPORT `0x16721de` (0x238), RESOURCE `0x1674000`, EXCEPTION `0x1c81c14` (0x586ec, inside `.themida` VA range), SECURITY `0x94be10`, BASERELOC `0x20e1000`, TLS `0x1673028`. No DEBUG, no LOAD_CONFIG, no delay-imports. |
| TLS | Directory at RVA `0x1673028`; callbacks array first qword = 0 → **no TLS callbacks** |
| Exports (DLL name `QPlay.exe`) | `AmdPowerXpressRequestHighPerformance` @ RVA `0x9d70a0`, `NvOptimusEnablement` @ RVA `0x9d70a4` — the standard AMD/Optimus GPU opt-in DWORDs (values materialize after unpack; file bytes there are compressed data) |
| Resources | `RT_ICON` ids 1–6 (lang 1033) + `RT_GROUP_ICON` id 1 — application icons only |

Sections (names mostly blanked by Themida; first 14 unnamed, then
`.exports`, `.imports`, `.tls`, `.rsrc`, `.themida`, `.boot`, `.reloc`):

| # | VA (RVA) | VirtualSize | RawSize | Entropy | Meaning |
|---|---|---|---|---|---|
| 0 | `0x1000` | `0x9afc10` | `0x426c09` | 7.989 | original `.text`, compressed |
| 1 | `0x9b1000` | `0x2f770` | `0x7fbc` | 7.909 | original data, compressed |
| 2 | `0x9e1000` | `0x219160` | `0x8d04c` | 7.977 | original `.rdata`, compressed |
| 3–6, 8–13 | various | — | — | 2.6–7.97 | further packed sections |
| 7 | `0xce6000` | `0x936d20` | 0 | — | original `.bss`/uninitialized |
| 14 | `0x1671000` | `0x1000` | `0x200` | 1.733 | `.exports` |
| 15 | `0x1672000` | `0x1000` | `0x600` | 3.063 | `.imports` (Themida anchor table) |
| 16 | `0x1673000` | `0x1000` | `0x200` | 0.320 | `.tls` |
| 17 | `0x1674000` | `0x31c00` | `0x31c00` | 7.557 | `.rsrc` (icons) |
| 18 | `0x16a6000` | `0x672000` | 0 | — | `.themida` RWX unpack target |
| 19 | `0x1d18000` | `0x3c8800` | `0x3c8800` | 7.952 | `.boot` Themida loader + compressed payload |
| 20 | `0x20e1000` | `0x1000` | `0x10` | 2.875 | `.reloc` |

Every code/data section is ~2× larger virtual than raw → the image is
packed. Static disassembly of section 0 is garbage.

### Visible imports (Themida anchors — 1 function per DLL)

| DLL | Function | IAT VA |
|---|---|---|
| kernel32.dll | `GetModuleHandleA` | `0x141672320` |
| SDL2.dll | `SDL_GetCurrentAudioDriver` | `0x141672330` |
| SDL2_mixer.dll | `Mix_AllocateChannels` | `0x141672340` |
| ADVAPI32.dll | `CryptAcquireContextA` | `0x141672350` |
| CRYPT32.dll | `CertCloseStore` | `0x141672360` |
| dbghelp.dll | `MiniDumpWriteDump` | `0x141672370` |
| GDI32.dll | `BitBlt` | `0x141672380` |
| IPHLPAPI.DLL | `GetAdaptersInfo` | `0x141672390` |
| msvcrt.dll | `___lc_codepage_func` | `0x1416723a0` |
| ole32.dll | `CoCreateInstance` | `0x1416723b0` |
| libwinpthread-1.dll | `clock_gettime` | `0x1416723c0` |
| SHELL32.dll | `DragQueryFileA` | `0x1416723d0` |
| USER32.dll | `AdjustWindowRectEx` | `0x1416723e0` |
| WS2_32.dll | `WSACleanup` | `0x1416723f0` |
| steam_api64.dll | `SteamAPI_GetHSteamPipe` | `0x141672400` |

Raw ASCII/UTF-16 scan of Era.exe finds only DLL name strings plus
`SDL_GetCurrentAudioDriver` / `SteamAPI_GetHSteamPipe`. No
`StreamingAssets`, `gamecontrollerdb`, `SteamAPI_Init`, `SDL_Init`, or
`Mix_OpenAudio` strings (ASCII or wide). Those names exist only in the
`Era` ELF. This one-per-DLL table is the Themida loader forcing the DLLs
to load; the real import/call graph is resolved after unpacking.

---

## 2. Era.exe entry point → post-unpack OEP (what can be traced statically)

Entry stub in `.boot` (file offset `0x583658`):

```
0x141d18058  call 0x141d181df            ; E8 82 01 00 00
0x141d1805d  ...decompressor body...     ; reached again via `call rax`
0x141d181df  pop rax                     ; rax = 0x141d1805d (return address)
             push rbx/rcx/rdx/rsi/rdi/rbp
             mov rbx, rax
             sub rbx, 0x05               ; rbx = entry VA 0x141d18058
             mov ecx, 0x672058
             sub rbx, rcx                ; rbx = 0x1416a6000 = .themida base
             mov eax, 0xfb0a8
             add rax, rbx                ; rax = .themida+0xfb0a8
             cmp dword [rax], 0          ; unpacked yet?
             jnz skip_unpack
             ; stack args (rbx, 0, rbx, 0, rcx=0x141d1822c), call rax
             ; rax here = 0x141d1805d decompressor
skip_unpack: mov eax, 0xfb0a8; add rax, rbx; jmp rax
```

Decompressor at `0x141d1805d`: builds an `r10` frame, loads
src = `[r10+0x10]`, dst = `[r10+0x20]`, count = `[r10+0x28]`, then a
bit-flag LZ copy loop (`add dl,dl` / `adc`, `rep movsb`, back-reference
copies). Classic Themida SecureEngine unpacker.

**Original entry point (OEP): RVA `0x17a00a8`, VA `0x1417a00a8`**
(`.themida` base `0x16a6000` + `0xfb0a8`), subject to ASLR base. The
`.themida` section has **no raw data** in the file — that code only
exists in memory after unpacking.

To get Era.exe's exact SDL → audio → Steam → asset order: run the binary
on Windows/x86, break at the OEP above, dump the unpacked image, then
re-run import/xref analysis on the dump. On this arm64 host the
x86-64 binary cannot execute natively; the logical order below is taken
from the identical unprotected Linux build instead.

---

## 3. Logical startup order (from the `Era` ELF, same engine)

ELF vaddrs below equal file offsets (`Era`: entry `0xd30c0`, `.text`
`0xc0c00` size `0x73a722`, `.rodata` `0x7fc000`). PLT stubs were mapped
via `.rela.plt` + `.plt.sec`; call sites are `E8 rel32` targets.

`main_start` (guard byte `[0x1431d61]`; re-entry logs
`already done a main_start`):

1. **Steam identity/init** — `call 0x436934` at `0x470916`, args
   `(edi = launchAppId from 0xe8444, esi = expectedAppId from 0xe8500)`.
   Inside `0x436934`:
   - `SteamAPI_RestartAppIfNecessary(appId)` (stub `0xbe990`, call `0x43697c`); if true → log `Steam: restarting via Steam client.`, return fail.
   - `SteamAPI_Init()` (stub `0xbecb0`, call `0x43699e`); fail → `Steam: SteamAPI_Init() failed. Steam client may not be running.`, return fail.
   - AppId check via interface helper `0x435ccb`, vcall `[vtable+0x48]`; mismatch → `Steam: launch game does not match the active Steam App ID.`, `SteamAPI_Shutdown()` (stub `0xbe670`, calls `0x4369ff`, `0x436ed2`), return fail.
   - Match → globals `[0x1431a00]=1` (steam ready), `[0x1431a02]=1` later; `SteamAPI_ManualDispatch_Init()` at `0x436a15`; helper `0x4361d6` at `0x436a1a` (input/auth setup); log `Steam: init OK, appId=<id>` (+ ` (PlayTest)` if the alt id matched) at `0x436a3f`.
2. **StreamingAssets gate** — `call 0x218698` at `0x47094b` (arg: string built from `rdi`). Inside: builds `<base>StreamingAssets.zip` (string @ `0x8d659a`, lea `0x218868`), existence helper `0xe1de4` (call `0x21888b`); missing → log category `files`: `Steam startup blocked: StreamingAssets.zip is missing.` (lea `0x2188af`; `mov ebx,0` at file `0x2188ff`) and return fail. Present → platform/persistent-dir helpers `0x2190e2` (`0x218918`) and `0x219456` (`0x218935`), then vcall `[vtable+0x198]` with `esi=1` (`0x218977`).
3. **Platform/window** — helpers `0x4757ce`, `0x4757de`, `0x470864`; window create `0x108bce(obj, 640, 480)` (call `0x47099e`; `esi=0x280`, `edx=0x1e0`); title `Quattro Play` (append at `0x4709a7`).

Audio init is a **virtual method** at `0xd9c08` (endbr64; vtable slot in
`.data.rel.ro` VA `0xa9a950`, RELATIVE reloc at file `0x7158`), object
fields `+8` = audio-ready, `+9` = audio-failed:

1. `SDL_InitSubSystem(0x10)` (`SDL_INIT_AUDIO`), call `0xd9c4d`; fail → `Failed to init SDL2 audio: ` + `SDL_GetError()`, category `sounds`, set failed, return.
2. `Mix_Init(0x1a)` (MOD|MP3|OGG), call `0xd9cf0`; missing decoders logged but non-fatal.
3. `Mix_OpenAudio(22050, 0x8010 /*AUDIO_S16LSB*/, 2, 4096)`, call `0xd9d9b`; fail → `Mix_Quit` + `SDL_QuitSubSystem(0x10)`, set failed, return.
4. `Mix_AllocateChannels(32)`, call `0xd9e46`.
5. `SDL_GetCurrentAudioDriver()` (call `0xd9e4b`) + `Mix_QuerySpec(...)` → log `SDL2 audio loaded (driver: …)`, set ready, return.

Steam auth/input details:
- `SteamAPI_ISteamUser_GetAuthSessionTicket` — stub `0xbe7e0`, call `0x43628a`; `SteamAPI_ISteamUser_CancelAuthTicket` — stub `0xbfda0`, calls `0x436251`, `0x4362d2`, `0x436ead`; `SteamAPI_ISteamUser_GetSteamID` — stub `0xbfe10`, call `0x435726`.
- `SteamAPI_GetHSteamPipe` — stub `0xbf460`, call `0x436cb3`; `SteamAPI_GetHSteamUser` — stub `0xc0830`, calls `0x435c61`, `0x435cf7`, `0x438054`.
- Strings: `Steam: auth ticket ready` (xref lea `0x436569`), `Steam: auth ticket refused, result ` (lea `0x43658d`), `Steam: no auth ticket`, `Steam Input: init OK`, `Steam Input: action set 'GameControls' …`, `Steam Virtual Gamepad`.

Network/socket layer (BSD sockets imported from libc):
- Client-connect helper around `0xd5b37`: `socket` (`0xd5b37`), `setsockopt` (`0xd5b75`, `0xd5b96`), `connect` (`0xd5bed`).
- Main game socket cluster `0x3b3xxx–0x3b6xxx`: `gethostbyname` `0x3b3d95`, `inet_addr` `0x3b3e29`/`0x3b43bb`/`0x3b5537`, `bind` `0x3b475c`, `listen` `0x3b47e1`, `accept` `0x3b57b2`, `send` `0x3b5584`, `sendto` `0x3b5563`, `recv` `0x3b4c7b`, `recvfrom` `0x3b4bc4`, `select` `0x3b5026`, `getsockopt` `0x3b50f6`, `setsockopt` `0x3b4719`/`0x3b5a06`.
- Login strings: `Connecting to the login server...` (string @ `0x8d7b40`, lea `0x230d93`), `Connecting to Login`, `Couldn't connect to the server`, `You have been disconnected from the game server.`, `/accounts/login.php?uname=`.

---

## 4. Asset loading: formats and archive readers

### StreamingAssets inventory (from `StreamingAssets.zip`, `offline/` → `StreamingAssets/`)

| Path | Files | Extensions |
|---|---|---|
| top level | 2 | `Default-Landscape.png`, `gamecontrollerdb.txt` |
| `fonts/` | 11 | ttf 10, otf 1 |
| `levels/` | 963 | png 617, gif 110, gani 95, bmp 65, tga 27, ttf 16, mng 15, mp3 13, txt/xp/xps/wb4/uis 1 each |
| `maps/` | 4 | jpg 4 (`era_ip-mapdec13.jpg`, `era_ip-mapfeb13.jpg`, `eraiphone_map_1.jpg`, `eraiphone_map_2.jpg`) |
| `sounds/` | 67 | wav 67 |

`levels/` subdirs: bodies, emoticons, fonts, ganis, guistyles(+`toon_small.wba`), hats, heads, images(+~20), music, shields, tiles.

### VFS / archive layer (`Era` ELF)

- Registration function (ends `0x108653`) builds three search objects via helper `0xfa526`:
  - archive extensions `.zip,.wba,.ods` (string xref lea `0x108496`) → global `[0xaeead8]`;
  - search root `tileobjects/` → global `[0xaeeae0]`;
  - root list `levels/,levels3d/,translations/,offline/,tileobjects/,updatepackages/,profiles/,maps/,abuse/,cocotofish/,cocotokartdata/,dinosmashdata/,minigolf/,scorched3ddata/` (string @ `0x7fdc80`, lea `0x108496` region) → global `[0xaeeae8]`.
- Zip extraction loop (around `0x107ca4`–`0x10802d`) walks archive entries and logs `Unzipped <entry> into <dir>.` (string @ `0x7fdb48`, lea `0x107fc7`; ` into ` / `.` appended, log helper `0x10114c`). The zip reader is **statically linked** — no dynamic zlib/unzip import; embedded string `unzip 1.01 Copyright 1998-2004 Gilles Vollant` (minizip + zlib inflate). Archive suffixes also seen: `.gpake,.gpak,.zip,.wba,.mdt,.ods,.kmz`.
- Gate order matters: the zip must exist *before* Steam init returns success (§3 step 2), and loose files are only read through these mounted roots.

### Per-category loaders

- **Fonts** (`fonts/*.ttf`, `*.otf`, plus `levels/fonts/*.ttf`): decoded by a statically linked font engine (embedded FreeType cmap strings `tt-cmaps`/`postscript-cmaps`); no dynamic `FT_*`/`TTF_*` import. Default faces referenced in code: `levels/fonts/arialbd.ttf`, `levels/fonts/dosis_medium.ttf`.
- **Images** (png/gif/bmp/tga/mng/jpg): statically linked decoders + sokol-gfx (`sg_` VALIDATE_* strings) renderer; no dynamic png/jpeg imports.
- **Levels/animation**: `.gani` Graal animations (95 in `levels/ganis/`), sprites under bodies/heads/hats/shields/tiles; downloadable level bundles referenced as `-gmap-pc-.assetbundle`, `-nw-pc-.assetbundle`, etc. (string evidence).
- **Maps**: preview JPGs in `maps/` (4 files above); real level data comes via the assetbundle/update-package mechanism, not loose files.
- **Sounds/music**: `SDL_RWFromFile` (stub `0xbece0`, call `0xda992`) / `SDL_RWFromConstMem` (stub `0xbf710`, call `0xd9ba7`) → `Mix_LoadWAV_RW` (stub `0xc0520`, calls `0xda96b`, `0xda99f`); music via `Mix_LoadMUS_RW` (stub `0xc0540`, call `0xda166`), `Mix_LoadMUS` (call `0xda17c`), played with `Mix_PlayMusic` (call `0xda1f1`). Mixer initialized with MOD|MP3|OGG decoders (§3).
- **Gamepad DB** (`gamecontrollerdb.txt`, SDL mapping text format): loader fn `0x2369dc`, called at `0x219369`; inner parser `0x2367f8` (calls `0x236a59`, `0x236a89`); apply fn `0x235192` (calls `0x236b00`, `0x437b68`). Logic:
  1. If the zip contains the entry (exists-helper `0xd6110` on global `[0x14273f0]`) → path `StreamingAssets.zip/offline/gamecontrollerdb.txt` (lea `0x236a13`); else loose `gamecontrollerdb.txt` (lea `0x236a32`).
  2. Parse it; then parse user override `gamecontrollerdb_user.txt`.
  3. If mapping count `[0x142742c] == 0` → log `[GamepadDB] WARNING: gamepad database is EMPTY (platform=%s) -- no controller will be recognised. Expected gamecontrollerdb.txt next to the game data.` (platform via helper `0xd6ba4`).
  4. If the DB file exists and applied-flag `[0x1427438]==0` → apply via `0x235192`.

Note: Era.exe itself contains none of these loaders statically (packed);
all of the above is the equivalent unprotected ELF build.

---

## 5. Windows DLL/API → Android SDL2 / POSIX replacement map

Era.exe direct imports are only the 15 anchors in §1; the bundled
`SDL2.dll` / `SDL2_mixer.dll` / `steam_api64.dll` additionally import
KERNEL32/USER32/GDI32/ADVAPI32/IMM32/WINMM/SHELL32 themselves. On Android
those whole Win32 stacks are replaced by native SDL2/SDL2_mixer `.so`
builds — no per-call translation needed for SDL itself.

| Windows DLL!API (Era.exe) | Android / POSIX replacement |
|---|---|
| `kernel32!GetModuleHandleA` | `SDL_GetBasePath()` for the exe dir; `dladdr()`/`dl_iterate_phdr` for module base. |
| `SDL2!SDL_GetCurrentAudioDriver` | SDL2-for-Android: same API, returns `openslES`/`aaudio` driver name. Direct keep. |
| `SDL2_mixer!Mix_AllocateChannels` | SDL2_mixer-for-Android: same API. Direct keep. |
| `ADVAPI32!CryptAcquireContextA` | OpenSSL `EVP_*` (ELF already links `libcrypto`: `EVP_PKEY_assign`, `PEM_read_bio_X509`, `PKCS8_PRIV_KEY_INFO_free`…); secrets via AndroidKeyStore. Drop CryptoAPI. |
| `CRYPT32!CertCloseStore` | OpenSSL `X509_STORE_free` / `PEM_*` cleanup. Drop CertStore. |
| `dbghelp!MiniDumpWriteDump` | No equivalent: signal handler + `backtrace()`/`unwind` tombstone, or Breakpad/Crashlytics. |
| `GDI32!BitBlt` | SDL_Renderer / OpenGL ES 2.0 texture blit (sokol `sg_` path already does this). Drop GDI. |
| `IPHLPAPI!GetAdaptersInfo` | `getifaddrs()` (POSIX/Android) for interface/GA. |
| `msvcrt!___lc_codepage_func` | POSIX `setlocale`/`newlocale` (limited on Android) or ICU/`SDL_GetLocale`. |
| `ole32!CoCreateInstance` | JNI bridge (`SDL_AndroidGetJNIEnv`, SDLActivity) to Java/Kotlin framework APIs; COM objects have no counterpart. |
| `libwinpthread-1!clock_gettime` | POSIX `clock_gettime(CLOCK_MONOTONIC)` in bionic libc; all `pthread_*` in libc (`-lpthread` is a no-op stub). Drop libwinpthread entirely. |
| `SHELL32!DragQueryFileA` | Android intents (`ACTION_VIEW`/`ACTION_SEND`, `onNewIntent` URI); SDL file-drop events are unsupported on Android. |
| `USER32!AdjustWindowRectEx` | `SDL_CreateWindow` + `SDL_GetDisplayUsableBounds`/window flags; Android sizing is owned by `SDLActivity`. |
| `WS2_32!WSACleanup` | Nothing to clean up: BSD sockets are native (`socket/connect/send/recv/select`…); drop `WSAStartup`/`WSACleanup` pairing. The socket layer (§3) ports 1:1. |
| `steam_api64!SteamAPI_GetHSteamPipe` | **No Steam client on Android.** Stub the Steamworks surface (`SteamAPI_Init`, `…_RunCallbacks`, auth ticket, input, …) to no-ops returning failure/false — but see the startup-gate warning below — or reimplement behind the same interface. |
| `SDL2.dll` (whole) | `libSDL2.so` Android build loaded by `SDLActivity`; Win32/GDI/IMM/WINMM internals vanish. |
| `SDL2_mixer.dll` (whole) | `libSDL2_mixer.so` Android build; MIDI/WINMM backend replaced by the Android mixer backend. |
| `steam_api64.dll` (whole) | Not shipped on Android; provide a stub `libsteam_api` or compile the Steam calls out. Its own imports (`KERNEL32`, `ADVAPI32 Reg*`, `SHELL32 ShellExecuteW`) have no Android need. |
| `libwinpthread-1.dll` (whole) | bionic pthread in libc; nothing to ship. |

Startup-gate warning for the port: `main_start` returns failure if
`SteamAPI_Init` fails **and** if `StreamingAssets.zip` is missing
(§3 steps 1–2). A no-op Steam stub that returns failure will abort
startup exactly like a missing Steam client does here
(`Steam: SteamAPI_Init() failed. Steam client may not be running.`).
The Android build must either bypass that gate or make the stub report
success (and skip the auth-ticket/login flow, falling back to the plain
socket login: `Connecting to the login server...` →
`/accounts/login.php?uname=…`).

Other porting notes from the strings: persistent-directory resolution is
explicitly gated (`Steam startup blocked: persistent directory cannot be
resolved.`, `Steam migration blocked: custom persistent directory is
absent or inaccessible.`, `…this game's Unity data directory has not been
measured on this platform…`) — on Android resolve via
`SDL_GetPrefPath()`/`AAssetManager` + internal storage. The extracted
`StreamingAssets/` currently mirrors the zip's `offline/` folder; at
runtime the game opens `StreamingAssets.zip/offline/…` paths, so either
ship the zip as-is (read via the bundled minizip reader / `AAssetManager`)
or extract to internal storage at first run (the `Unzipped … into …`
path).

---

## 6. Address index (for follow-up disassembly)

Era.exe: entry `0x141d18058` → unpack helper `0x141d181df` →
decompressor `0x141d1805d` (arg ptr `0x141d1822c`) → OEP
`0x1417a00a8`. IAT `0x141672320`–`0x141672400` (§1). Exports
`0x1409d70a0` / `0x1409d70a4`.

Era ELF: `main_start` guard `[0x1431d61]`, start logic around `0x4708xx`;
Steam init fn `0x436934` (Restart `0x43697c`, Init `0x43699e`, Shutdown
`0x4369ff`); auth ticket calls `0x43628a` / `0x436251` / `0x4362d2`;
streaming gate fn `0x218698` (missing-log lea `0x2188af`); audio init
method `0xd9c08` (SDL `0xd9c4d`, Mix_Init `0xd9cf0`, OpenAudio `0xd9d9b`,
AllocateChannels `0xd9e46`); sound load cluster `0xda166`–`0xda99f`;
gamepad loader `0x2369dc` (parser `0x2367f8`, apply `0x235192`);
VFS registration ending `0x108653`; unzip loop around `0x107ca4`;
socket clusters `0xd5b37` and `0x3b3d95`–`0x3b665d`.

_Correction vs. the first recon pass: an early PLT map was off by one
stub (16 bytes) due to a dynsym index shift; all stub/call-site addresses
above are from the corrected `.rela.plt`+GOT mapping and were verified
against rizin's `sym.imp.*` annotations._

## 7. Porting TODO — functions still needed to get past title/login screen

The scaffold in `android/` stubs Steam and provides a minimal SDL2 event
loop. To reach and pass the title/login screen, the following functions
from §3 / §4 must be ported (in approximate order):

### Steam / identity (stubbed, must be wired to offline mode)
- `SteamAPI_Init` → stub returns success (done in `steam_stub.cpp`)
- `SteamAPI_RestartAppIfNecessary` → stub returns 0 (done)
- `SteamAPI_GetHSteamPipe` / `SteamAPI_GetHSteamUser` → return 0 (done)
- `SteamAPI_ISteamUser_GetAuthSessionTicket` → currently returns 0 (no ticket); login must fall back to account/password path (`/accounts/login.php?uname=…`)
- `SteamAPI_ISteamUser_GetSteamID` → returns 0; needed for display name / friend list
- `SteamAPI_ManualDispatch_Init/RunFrame` → no-op (done)
- `SteamAPI_Shutdown` → no-op (done)

### SDL2 audio (partially wired in main.cpp)
- `SDL_InitSubSystem(SDL_INIT_AUDIO)` + `SDL_GetError`
- `Mix_Init(0x1a)` (MOD|MP3|OGG)
- `Mix_OpenAudio(22050, AUDIO_S16LSB, 2, 4096)` + `Mix_Quit`/`SDL_QuitSubSystem` on failure
- `Mix_AllocateChannels(32)`
- `Mix_LoadWAV_RW` / `Mix_LoadMUS_RW` / `Mix_LoadMUS` (asset loading)
- `Mix_PlayMusic` / `Mix_PlayChannelTimed` (sound effects)

### Window / platform (SDL2 replaces Win32)
- `SDL_CreateWindow` (640×480) + `SDL_GetDisplayUsableBounds`
- `SDL_PollEvent` loop (replaces `AdjustWindowRectEx`/`BitBlt`)

### Asset VFS
- Zip extraction of `StreamingAssets.zip` into internal storage (mirrors `Unzipped … into …`)
- VFS registration: archive extensions `.zip,.wba,.ods`, roots `levels/, levels3d/, …, maps/, …`
- Font loading: `levels/fonts/arialbd.ttf`, `levels/fonts/dosis_medium.ttf` (FreeType)
- Image loading: PNG/GIF/BMP/TGA/MNG/JPG (statically linked decoders + sokol-gfx)
- Sound loading: `SDL_RWFromFile`/`SDL_RWFromConstMem` → `Mix_LoadWAV_RW`/`Mix_LoadMUS_RW`
- Gamepad DB: `gamecontrollerdb.txt` / `gamecontrollerdb_user.txt` parsing

### Network / login (BSD sockets, port 1:1)
- `socket`, `setsockopt`, `connect` (login server)
- `gethostbyname`, `inet_addr`, `inet_ntoa`
- `send`, `recv`, `select` (game server loop)
- `bind`, `listen`, `accept` (if hosting)
- `sendto`, `recvfrom` (if used)

### Still needed beyond title/login
- `getifaddrs` (replaces `GetAdaptersInfo`)
- `clock_gettime` (replaces `libwinpthread`)
- `SDL_GetBasePath` (replaces `GetModuleHandleA`)
- `CoCreateInstance` → JNI bridge to Android framework
- `CryptAcquireContextA`/`CertCloseStore` → OpenSSL/AndroidKeyStore
- `DragQueryFileA` → Android intents
- `MiniDumpWriteDump` → crash reporting
- `AdjustWindowRectEx` → SDL window sizing
- `WSACleanup` → no-op on Android
