# Contributing / Release process

### Release process (step by step)
Branches: `main` = stable, receives changes only at the end, never during development. `dev` = development, all work commits go here.
1. Work and commit on `dev`. The version lives in `AlpsHID.xcodeproj/project.pbxproj` (`MARKETING_VERSION`, `CURRENT_PROJECT_VERSION`, `MODULE_VERSION`); `Info.plist` reads it. Current target: `2.1.0`.
2. Push `dev`. The CI starts **only** if app files changed (`AlpsHID/**`, `AlpsHID.xcodeproj/**`). It builds Debug and Release, runs the Clang analyzer and creates a new pre-release `pre-2.0.N` (`pre-2.0.1`, `pre-2.0.2`, ...) with the zips. Any other change (`*.md`, `Docs/`, `.gitignore`, `.github/`) does not start a build.
3. Download the zips from the pre-release and test on real hardware (Dell Latitude 5280: boot, gestures, 2-3 sleep/wake cycles; check `kextstat | grep -i alps` and `sudo dmesg | grep -i alps`).
4. If something is wrong, fix it on `dev` and repeat from step 2.
5. When tests are done: update `CHANGELOG.md`, then merge `dev` -> `main`.
6. The push to `main` makes the CI build and publish the **official release** `V<version>` (e.g. `V2.1.0`) with the zips. If the merge changes no app file, no build runs and no release is created.
7. Never move or delete the tag of an official release.
8. Cleanup: old Actions runs can be deleted (Actions -> run -> *Delete workflow run*); this does not affect the code.

### Local build
VoodooInput is **not** in the repository: use the official acidanthera one. Download it with its `Scripts/bootstrap.sh` from the repo root (same step as in `.github/workflows/main.yml`); it is created in the git-ignored `VoodooInput/` folder. `MacKernelSDK` must be cloned next to it.

Note: T4/USB changes can only be marked as tested after someone runs them on T4 hardware (see `CHANGELOG.md`).

<details>
<summary>Italiano</summary>

### Procedura di rilascio (passo per passo)
Rami: `main` = stabile, riceve modifiche solo alla fine, mai durante lo sviluppo. `dev` = sviluppo, tutti i commit di lavoro vanno qui.
1. Lavora e fai commit su `dev`. La versione è in `AlpsHID.xcodeproj/project.pbxproj` (`MARKETING_VERSION`, `CURRENT_PROJECT_VERSION`, `MODULE_VERSION`); `Info.plist` la legge da lì. Obiettivo attuale: `2.1.0`.
2. Fai push di `dev`. La CI parte **solo** se cambiano file dell'app (`AlpsHID/**`, `AlpsHID.xcodeproj/**`). Compila Debug e Release, esegue l'analyzer Clang e crea una nuova pre-release `pre-2.0.N` (`pre-2.0.1`, `pre-2.0.2`, ...) con gli zip. Ogni altra modifica (`*.md`, `Docs/`, `.gitignore`, `.github/`) non fa partire nessuna build.
3. Scarica gli zip dalla pre-release e provali su hardware reale (Dell Latitude 5280: avvio, gesture, 2-3 cicli sleep/wake; controlla `kextstat | grep -i alps` e `sudo dmesg | grep -i alps`).
4. Se qualcosa non va, correggi su `dev` e ripeti dal punto 2.
5. A test finiti: aggiorna `CHANGELOG.md`, poi merge `dev` -> `main`.
6. Il push su `main` fa compilare la CI e pubblicare la **release ufficiale** `V<versione>` (es. `V2.1.0`) con gli zip. Se il merge non tocca file dell'app, non parte nessuna build e non si crea la release.
7. Non spostare né cancellare mai il tag di una release ufficiale.
8. Pulizia: le vecchie esecuzioni di Actions si possono cancellare (Actions -> run -> *Delete workflow run*); non incidono sul codice.

### Build locale
VoodooInput **non** è nel repository: usa quello ufficiale acidanthera. Scaricalo con il suo `Scripts/bootstrap.sh` dalla root del repo (stesso passo di `.github/workflows/main.yml`); viene creato nella cartella `VoodooInput/`, ignorata da git. `MacKernelSDK` va clonato accanto.

Nota: le modifiche T4/USB si possono considerare testate solo dopo una prova su hardware T4 (vedi `CHANGELOG.md`).

</details>
