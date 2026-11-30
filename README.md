# PSXPi – emulatore PlayStation bare metal per Raspberry Pi 4

PSXPi avvia direttamente l'emulatore PS1, **senza Linux**: si accende il Pi e
dopo pochi secondi compare il menu. Sotto ci sono:

- **[PCSX-ReARMed](https://github.com/libretro/pcsx_rearmed)** (core libretro) con ricompilatore dinamico ARM64 e GPU NEON
- **[Circle](https://github.com/rsta2/circle) + [circle-stdlib](https://github.com/smuehlst/circle-stdlib)** per l'hardware (HDMI, USB, SD, audio) e la libreria C newlib
- un frontend scritto apposta (`src/`), con menu, gestione del controller, salvataggi e configurazione

## Requisiti

- Raspberry Pi 4, Pi 400 o CM4
- scheda microSD formattata **FAT32** (prima partizione)
- controller USB (PS3/PS4/PS5, Xbox 360/One, Switch Pro, 8BitDo e pad HID generici) e/o tastiera USB
- TV o monitor HDMI (uscita HDMI0, quella vicina all'alimentazione)

## Installazione rapida

Scarica `PSXPi-rpi4-sdcard.zip` dalla pagina [Releases](https://github.com/ivan0174-hue/psx-bare-metal/releases),
se è stato pubblicato, oppure compila da te (vedi sotto). I BIOS e i giochi non sono inclusi.

1. Copia **tutto il contenuto** della cartella `sdcard/` nella radice della microSD.
2. Metti i giochi in `psx/games/` (anche in sottocartelle) e, se li hai, i BIOS in `psx/bios/`.
3. Inserisci la SD nel Pi e accendilo.

```
SD:/
├── start4.elf, fixup4.dat, bcm2711-*.dtb   firmware Raspberry Pi
├── armstub8-rpi4.bin, kernel8-rpi4.img     PSXPi
├── config.txt, cmdline.txt
└── psx/
    ├── bios/    scph1001.bin, scph5501.bin, scph5502.bin, ...
    ├── games/   .cue/.bin  .chd  .pbp  .iso  .m3u  .exe
    ├── saves/   memory card (create automaticamente, una per gioco)
    ├── states/  stati di salvataggio (10 slot per gioco)
    └── psxpi.cfg  impostazioni (create dal menu)
```

## Uso

| Azione | Controller | Tastiera |
|---|---|---|
| Muoversi nel menu | croce / levetta | frecce |
| Conferma | X (croce) o Start | Invio, Z |
| Indietro | O (cerchio) | Backspace, Esc |
| Pagina su/giù | L1/R1, sinistra/destra | |
| **Aprire il menu in gioco** | **Select + Start**, tasto PS/Home | **Esc** o F1 |

Tastiera in gioco: Z = X, X = O, A = Quadrato, S = Triangolo, Q/W = L1/R1,
E/R = L2/R2, Invio = Start, Spazio o Shift destro = Select.

**Menu principale:** Avvia un gioco · BIOS (automatico / HLE / file scelto) ·
Opzioni · Configura controller · Informazioni · Riavvia.

**Menu in gioco:** Riprendi · Salva/Carica stato (slot 0–9) · Cambia disco
(multi-disco) · Reset · Cambia gioco · Opzioni · Esci.

Quando cambi gioco mentre ne stai già usando uno, il Pi si riavvia (pochi
secondi) e carica il nuovo gioco con l'emulatore "pulito": è il modo più
affidabile in bare metal.

### Opzioni

- **Uscita audio**: HDMI, jack 3.5 mm o disattivato (applicata al riavvio)
- **Regione**: automatica / NTSC / PAL
- **Controller**: digitale oppure DualShock (analogico)
- **Salto fotogrammi**: no / automatico (utile se un gioco rallenta)
- **Sincronia verticale**, **Mostra FPS**, **Rendering alta risoluzione** (2x, più pesante),
  **Dithering**, **Logo BIOS all'avvio**, **Interpolazione audio**

### Controller non riconosciuto?

I pad "noti" funzionano subito. Per un pad generico, se i tasti sono sbagliati usa
*Configura controller → Configura il controller 1*: premi i tasti richiesti uno alla
volta (se non premi nulla per 8 secondi il tasto viene saltato). La mappatura viene
salvata in `psx/psxpi.cfg`.

### BIOS

Con un BIOS originale la compatibilità è migliore. Metti i file `.bin` in
`psx/bios/` e scegli dal menu **BIOS**:
- *Automatico*: usa il BIOS adatto alla regione del gioco tra quelli presenti
- *HLE*: BIOS integrato, nessun file richiesto (molti giochi funzionano comunque)
- un file specifico

I BIOS e i giochi devono provenire da console e dischi che possiedi.

## Compilare dai sorgenti

Su Ubuntu/Debian (x86_64 o ARM64):

```bash
sudo apt install git make gcc-aarch64-linux-gnu texinfo
git clone https://github.com/ivan0174-hue/psx-bare-metal
cd psx-bare-metal
./build.sh            # scarica le dipendenze, applica le patch, compila
```

Il risultato è in `sdcard/` (cartella esclusa da git). Lo script fissa le revisioni di circle-stdlib,
Circle e PCSX-ReARMed con cui il progetto è stato verificato.

### Come funziona (per chi vuole modificarlo)

- `patches/pcsx-circle.patch` – aggiunge la piattaforma `circle` al Makefile del
  core (niente thread, niente mmap, libreria statica) e mette la cache del
  ricompilatore nella sezione `.jit`.
- `patches/circle-jit.patch` – Circle marca come non eseguibile tutta la memoria
  dopo il codice; la patch rende eseguibile solo l'area `.jit` (16 MB) così il
  ricompilatore dinamico può girare.
- `compat/` – header minimi (`sys/mman.h`, `endian.h`) mancanti in newlib.
- `src/frontend.cpp` – implementazione delle callback libretro (video RGB565,
  audio a 44,1 kHz che regola anche la velocità, input, opzioni del core, cambio disco).
- `src/video.cpp` – framebuffer HDMI a doppio buffer: l'altezza è 480 righe e la
  larghezza segue le proporzioni dello schermo, così l'immagine 4:3 resta centrata e
  non deformata; il GPU del Pi la scala a tutto schermo.
- `src/menu.cpp`, `src/input.cpp`, `src/config.cpp`, `src/kernel.cpp` – menu, controller, configurazione, avvio.

Per il debug c'è un log sulla seriale (GPIO 14/15, 115200 baud).

## Limiti noti

- Usa un solo core della CPU (il core PCSX-ReARMed è compilato senza thread).
  Sul Pi 4 la gran parte dei giochi va a velocità piena; per i più pesanti
  attiva il salto fotogrammi automatico ed evita il rendering in alta risoluzione.
- Niente vibrazione, pistole ottiche, mouse, Multitap e lettore CD fisico.
- Solo l'uscita HDMI0.
- Il Pi 5 non è supportato (servirebbe una build `-r 5`, non provata).

## Licenze

PCSX-ReARMed è GPLv2, Circle e circle-stdlib sono GPLv3: anche PSXPi è
distribuito sotto **GPLv3**. Il firmware Raspberry Pi è soggetto a `LICENCE.broadcom`.
