# AlpsHID (Italiano)

**Lingue:** [English](README.md) | Italiano &nbsp;|&nbsp; **Modifiche:** [`CHANGELOG.md`](CHANGELOG.md) &nbsp;|&nbsp; **Contribuire / rilascio:** [`CONTRIBUTING.md`](CONTRIBUTING.md)

Kernel extension (kext) per macOS che porta le gesture multitouch native (come Magic Trackpad 2), il TrackPoint e un ripristino affidabile dopo sleep/wake sui touchpad **ALPS** (`0x044E`) e **Cirque** (`0x0488`) T4/U1. Si basa su **VoodooInput** (e su **VoodooI2C** / **VoodooI2CHID** per i dispositivi I2C).

| Versione | Stato |
|---|---|
| `2.0.0` | Release stabile (`main`) |
| `2.1.0` | In sviluppo (`dev`, pre-release `pre-2.0.N`) |

> **Testato solo su Dell Latitude 5280** (ALPS U1, PID `0x120B`, I2C). Le modifiche T4/USB non sono testate su hardware.

## Novità 2.0.0
- Corretta la race condition sleep/wake che faceva fallire il reinit dopo il risveglio (`0xe00002d5`): 0 errori nei cicli di test, anche con coperchio chiuso 5 minuti.
- Più sicurezza allo spegnimento: i timer non agiscono più su un'interfaccia HID rimossa.
- Diagnostica migliore: banner di avvio con data di build, `Wake reinit ok in N ms`, boot-arg `-alpshidverbose` e `DebugStats` nell'I/O Registry.

## Installazione
1. Inserisci **`AlpsHID.kext`** con **OpenCore** o **Clover**, insieme a **`VoodooInput.kext`** aggiornato (e **`VoodooI2C.kext`** + **`VoodooI2CHID.kext`** per touchpad I2C).
2. Chiavi opzionali in `AlpsHID.kext/Contents/Info.plist`:
   - **`PhysicalScale`** (numero, default `100`, da `50` a `400`): regola la distanza dello scroll a due dita.
   - **`QuietTimeAfterTyping`** (numero, default `500` ms): ignora il touchpad mentre scrivi.
   - **`VoodooInput Trackpoint`** (dizionario): pulsanti, deadzone, moltiplicatori del mouse e dello scroll.

## Debug e verifica
- Boot-arg **`-alpshiddbg`**: log di debug (solo build Debug). **`-alpshidverbose`**: registra anche ogni report HID (molto rumoroso, usalo per catture brevi).
- Contatori in `ioreg -l -w0 -r -c AlpsHIDEventDriver | grep -A8 DebugStats` (`SleepCount`, `WakeCount`, `ReinitOk`, `ReinitFail`, `PollStarts`, `LastReinitMs`).
- Controlla la kext caricata: `kextstat | grep -iE "AlpsHID|VoodooI2C|VoodooInput"`
- Log: `sudo dmesg | grep -iE "AlpsHID|VoodooI2C"`
- Dopo uno sleep/wake ogni "Going to sleep" deve essere seguito da "Awake (I2C)" e "Wake reinit ok", senza "Wake reinit failed".

## Compilare dai sorgenti
```bash
git clone https://github.com/Baio1977/AlpsHID.git
cd AlpsHID
git clone https://github.com/acidanthera/MacKernelSDK.git
# header VoodooInput: esegui Scripts/bootstrap.sh di VoodooInput dalla root (vedi .github/workflows/main.yml)
xcodebuild -project AlpsHID.xcodeproj -scheme AlpsHID -configuration Release build
```

## Lavoro su repository e CI (sviluppo 2.1.0)
<details>
<summary>Mostra i dettagli</summary>

<br>

Lavoro fatto sopra la release 2.0.0 (dettagli in [`CHANGELOG.md`](CHANGELOG.md)):

- **Versioni:** release ufficiale `V2.0.0` pubblicata da `main`; `dev` punta a `2.1.0`. Le pre-release sono numerate `pre-2.0.1`, `pre-2.0.2`, ... fino alla release ufficiale `V2.1.0`.
- **CI (`.github/workflows/main.yml`):**
  - Compila solo se cambiano `AlpsHID/**` o `AlpsHID.xcodeproj/**`; documentazione, workflow e altre modifiche non fanno partire nessuna build.
  - Push su `dev`: build Debug + Release, analyzer Clang, nuova pre-release `pre-2.0.N` con gli zip.
  - Push su `main`: release ufficiale `V<versione>` con gli zip.
- **VoodooInput:** rimosso il vecchio submodule; le build usano il VoodooInput ufficiale acidanthera scaricato con il suo `Scripts/bootstrap.sh`.
- **Pulizia repository:** file utente di Xcode (`xcuserdata`) non più tracciati; `CHANGELOG.md`, i due README e `CONTRIBUTING.md` allineati al nuovo flusso.

</details>

## Schema di lavoro
`main` = stabile, riceve modifiche solo a test finiti. `dev` = sviluppo: il push su `dev` aggiorna la pre-release `pre-2.0.N`; dopo i test si fa il merge `dev` -> `main` e la release stabile `V<versione>` pubblicata dalla CI. Dettagli in [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Crediti
Derivato da [VoodooI2C / VoodooI2CHID](https://github.com/alexandred/VoodooI2C) e dal driver Linux [`hid-alps.c`](https://github.com/torvalds/linux/blob/master/drivers/hid/hid-alps.c). [@Baio1977](https://github.com/Baio1977) (manutenzione del fork), [@blankmac](https://github.com/blankmac) (autore originale), [@kprinssu](https://github.com/kprinssu) (integrazione VoodooInput), [Acidanthera](https://github.com/acidanthera) (`MacKernelSDK`, `VoodooInput`) e tutti i tester U1/I2C citati nel [README](README.md).
