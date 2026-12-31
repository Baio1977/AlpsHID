# Contributing / Release process

## English

### Release process (step by step)
Branches: `main` = stable, receives changes only at the end, never during development. `dev` = development, all work commits go here.
1. Work and commit on `dev`. The version lives in `AlpsHID.xcodeproj/project.pbxproj` (`MARKETING_VERSION`, `CURRENT_PROJECT_VERSION`, `MODULE_VERSION`); `Info.plist` reads it and it decides the tag.
2. Push `dev`. If app code changed (`AlpsHID/**`, `AlpsHID.xcodeproj/**`), the CI builds Debug and Release, runs the Clang analyzer and refreshes the pre-release `pre-X.Y.Z` with the zips. Docs-only changes (`*.md`, `Docs/`, `LICENSE`, `.gitignore`) do not start the CI. It can also be started by hand (*Run workflow*).
3. Download the zips from the pre-release and test on real hardware (Dell Latitude 5280: boot, gestures, 2-3 sleep/wake cycles; check `kextstat | grep -i alps` and `sudo dmesg | grep -i alps`).
4. If something is wrong, fix it on `dev` and repeat from step 2.
5. When tests are done: merge `dev` -> `main` (Pull Request).
6. Create the **stable release** `vX.Y.Z` with target `main` and tick *Set as the latest release*.
7. Never move or delete a tag of a stable release. Only the `pre-X.Y.Z` pre-release tag is moved by the CI.
8. Cleanup: old Actions runs can be deleted (Actions -> run -> *Delete workflow run*); this does not affect the code.

Note: T4/USB changes can only be marked as tested after someone runs them on T4 hardware (see `CHANGELOG.md`).

## Italiano

### Procedura di rilascio (passo per passo)
Rami: `main` = stabile, riceve modifiche solo alla fine, mai durante lo sviluppo. `dev` = sviluppo, tutti i commit di lavoro vanno qui.
1. Lavora e fai commit su `dev`. La versione è in `AlpsHID.xcodeproj/project.pbxproj` (`MARKETING_VERSION`, `CURRENT_PROJECT_VERSION`, `MODULE_VERSION`); `Info.plist` la legge da lì e decide il tag.
2. Fai push di `dev`. Se hai toccato il codice (`AlpsHID/**`, `AlpsHID.xcodeproj/**`), la CI compila Debug e Release, esegue l'analyzer Clang e aggiorna la pre-release `pre-X.Y.Z` con gli zip. Le modifiche solo di documentazione (`*.md`, `Docs/`, `LICENSE`, `.gitignore`) non fanno partire la CI. Si può avviare anche a mano (*Run workflow*).
3. Scarica gli zip dalla pre-release e provali su hardware reale (Dell Latitude 5280: avvio, gesture, 2-3 cicli sleep/wake; controlla `kextstat | grep -i alps` e `sudo dmesg | grep -i alps`).
4. Se qualcosa non va, correggi su `dev` e ripeti dal punto 2.
5. A test finiti: merge `dev` -> `main` (Pull Request).
6. Crea la **release stabile** `vX.Y.Z` con target `main` e spunta *Set as the latest release*.
7. Non spostare né cancellare mai il tag di una release stabile. Solo il tag della pre-release `pre-X.Y.Z` viene spostato dalla CI.
8. Pulizia: le vecchie esecuzioni di Actions si possono cancellare (Actions -> run -> *Delete workflow run*); non incidono sul codice.

Nota: le modifiche T4/USB si possono considerare testate solo dopo una prova su hardware T4 (vedi `CHANGELOG.md`).
