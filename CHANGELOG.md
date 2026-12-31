# Changelog

## 2.1.0 (in development / in sviluppo)

- Version bump on `dev`; pre-releases are numbered `pre-2.0.1`, `pre-2.0.2`, ... until the official `V2.1.0`. / Aumento versione su `dev`; le pre-release sono numerate `pre-2.0.1`, `pre-2.0.2`, ... fino alla release ufficiale `V2.1.0`.
- Repository: removed the old `VoodooInput` submodule; builds use the official acidanthera VoodooInput (CI bootstrap). / Repository: rimosso il vecchio submodule `VoodooInput`; le build usano il VoodooInput ufficiale acidanthera (bootstrap della CI).
- CI: builds only when `AlpsHID/**` or `AlpsHID.xcodeproj/**` change; `dev` pushes publish `pre-2.0.N`, `main` pushes publish `V<version>`. / CI: compila solo se cambiano `AlpsHID/**` o `AlpsHID.xcodeproj/**`; i push su `dev` pubblicano `pre-2.0.N`, quelli su `main` pubblicano `V<versione>`.

## 2.0.0 (official release / release ufficiale)

> Includes the work validated on the Dell as pre-release `pre-2.0.1` (built from `dev`). / Include il lavoro provato sul Dell come pre-release `pre-2.0.1` (da `dev`).

### English

**Fixed (tested on Dell Latitude 5280, ALPS U1 `0x120B`, I2C)**
- Sleep/wake race: a stray U1 mouse report arriving during the sleep transition re-armed `wake_timer` after it had been cancelled, so the post-wake reinit ran while the I2C bus was powering down and failed (`0xe00002d5`, "Wake reinit failed after 3 attempts"). The timer callback and the report handler now ignore/skip scheduling while the device is not awake. Validated with 3 consecutive sleep/wake cycles: 0 reinit failures (previously ~2 of 3 cycles failed).

**Improved (lifecycle hardening, low risk)**
- `start()` error paths now close the HID interface and undo partial setup.
- `handleStop()` releases the VoodooInput reference under the lock before freeing it.
- VoodooInput messages are sent through a retained reference instead of holding `client_lock` during `messageClient`.
- Product name is copied into an owned buffer.
- Documentation aligned with the code (`PhysicalScale`, `IOProbeScore`, log subsystem, supported PIDs, build steps); CI uses a read-only token except for the release upload, and the uploaded release keeps its own pre-release flag.

- Teardown hardening: the poll timer uses a local copy of the HID interface and `willTerminate()` marks the device not awake, so no timer acts on a removed interface.
- The post-wake log message now describes the real trigger (gap between touches, not an I2C fault).

**Debugging (no logic change)**
- New boot-arg `-alpshidverbose`: per-report logs (reports, finger coordinates, TrackPoint) only appear with it, in addition to `-alpshiddbg`.
- Start banner with PID, T4/U1, USB/I2C and build time; `Wake reinit ok in N ms (attempt N)` after every wake.
- Counters published in the I/O Registry as `DebugStats` (`SleepCount`, `WakeCount`, `ReinitOk`, `ReinitFail`, `PollStarts`, `LastReinitMs`), also in Release builds. Not yet tested on the Dell.

**T4/USB changes - NOT tested on hardware (compile + analyzer only)**
- Fallback polling stays active while a finger is down (`last_touch_ns`).
- Post-wake reinit is rescheduled with backoff (max 5 retries) if it fails.
- Unaligned pointer casts replaced with `memcpy`.
- `PRM_SYS_CONFIG_1` is read before setting the precision bit on non-BTNLESS devices.

**Known limitations**
- After wake the log may show `Post-wake I2C IRQ interval degraded (~2575 ms), enabling 100Hz adaptive fallback poll`. The pad works; this only causes extra I2C reads (audit item M-3, polling logic deliberately not changed yet).
- Not addressed: concurrency restructuring, quiet-time logic, U1 register validation, U1 physical scale, `message()` forwarding, T4 Y mapping, LICENSE file.

### Italiano

**Corretto (testato su Dell Latitude 5280, ALPS U1 `0x120B`, I2C)**
- Race sleep/wake: un report mouse U1 "randagio" arrivato durante la fase di sospensione riattivava `wake_timer` dopo che era stato annullato; la reinizializzazione partiva mentre il bus I2C si spegneva e falliva (`0xe00002d5`, "Wake reinit failed after 3 attempts"). Ora timer e gestore dei report non pianificano nulla se il dispositivo non è sveglio. Validato con 3 cicli sleep/wake consecutivi: 0 fallimenti (prima falliva circa 1 ciclo su 2-3).

**Migliorato (robustezza del ciclo di vita, rischio basso)**
- Nei percorsi di errore di `start()` l'interfaccia HID viene chiusa e l'inizializzazione parziale annullata.
- `handleStop()` rilascia il riferimento a VoodooInput sotto lock prima di liberarlo.
- I messaggi a VoodooInput usano un riferimento trattenuto, senza tenere `client_lock` durante `messageClient`.
- Il nome del prodotto viene copiato in un buffer interno.
- Documentazione allineata al codice (`PhysicalScale`, `IOProbeScore`, subsystem dei log, PID supportati, build); la CI usa un token in sola lettura tranne per il caricamento della release, che ora mantiene il proprio flag di pre-release.
- Hardening dello smontaggio: il timer di polling usa una copia locale dell'interfaccia HID e `willTerminate()` segna il dispositivo come non sveglio, così nessun timer agisce su un'interfaccia rimossa.
- Il messaggio di log post-wake ora descrive il vero trigger (intervallo tra tocchi, non un errore I2C).

**Debug (nessuna modifica alla logica)**
- Nuovo boot-arg `-alpshidverbose`: i log di ogni report (report, coordinate delle dita, TrackPoint) escono solo con questo, oltre a `-alpshiddbg`.
- Banner di avvio con PID, T4/U1, USB/I2C e ora di build; riga `Wake reinit ok in N ms (attempt N)` dopo ogni wake.
- Contatori nell'I/O Registry come `DebugStats` (`SleepCount`, `WakeCount`, `ReinitOk`, `ReinitFail`, `PollStarts`, `LastReinitMs`), anche nelle build Release. Non ancora testato sul Dell.

**Modifiche T4/USB - NON testate su hardware (solo compilazione + analyzer)**
- Il polling di fallback resta attivo con il dito appoggiato (`last_touch_ns`).
- La reinizializzazione post-wake viene ripianificata con attesa crescente (max 5 tentativi) se fallisce.
- Cast di puntatore non allineati sostituiti con `memcpy`.
- `PRM_SYS_CONFIG_1` viene letto prima di impostare il bit di precisione sui dispositivi non BTNLESS.

**Limiti noti**
- Dopo la wake nel log può comparire `Post-wake I2C IRQ interval degraded (~2575 ms), enabling 100Hz adaptive fallback poll`. Il trackpad funziona; causa solo letture I2C extra (punto M-3 dell'audit, logica di polling volutamente non modificata).
- Non affrontati: ristrutturazione della concorrenza, logica quiet-time, validazione registri U1, scala fisica U1, inoltro di `message()`, mappa Y del T4, file LICENSE.
