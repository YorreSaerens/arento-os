# Governance, Release Cycle, Launch Kit & Compliance

## Release-cyclus & Community
- **Kwartaalreleases** (elke 3 maanden een stabiele release met `.deb`, Live ISO, SHA-256 en SPDX 2.3 SBOM).
- **Community-kanalen**: GitHub Discussions, Matrix/Discord-server, publiek Roadmap-bord en `good first issue`-labels voor nieuwe bijdragers.
- **Financiering**: GitHub Sponsors & Open Collective (`.github/FUNDING.yml`) voor build-servers, domein en hardware-tests.

## Merknaam- & Domeincheck
- Formele controle bij **BOIP (Benelux)** en **EUIPO (EU)** op merknaam *"Arento OS"* in Nice-klasse 9 (besturingssystemen/software).
- Veiligstellen van domein `arento-os.org` met DNSSEC en HTTPS voor de GPG-ondertekende APT-repository (`scripts/publish-apt-repo.sh`).

## Reproducible Builds Verificatie
```bash
SOURCE_DATE_EPOCH=1767225600 cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_FLAGS="-ffile-prefix-map=${PWD}=. -fdebug-prefix-map=${PWD}=."
cmake --build build -j"$(nproc)"
sha256sum build/arento
```

## Lancering & Perskit
- **90-seconden demo-video**: boot -> Mica/Acrylic -> Snap Layouts -> Verkenner -> Instellingen -> Gaming/AI.
- **4K-screenshots**: licht & donker thema, multi-monitor, Widgets, Store & Pro Apps.
- **Publicatiekanalen**: `r/linux`, `r/unixporn`, Hacker News (*Show HN*) en DistroWatch-aanmelding zodra stabiele ISO live staat.
