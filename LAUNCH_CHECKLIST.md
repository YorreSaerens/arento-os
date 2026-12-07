# Arento OS — Externe Lancerings- & Publicatiechecklist

Alle technische code, CI-checks, regressietests (41 suites), documentatie en scripts zijn klaar in deze repository (`v0.20.1`).  
Hieronder staan de **externe (niet-code) stappen** die je zelf stap voor stap kunt afvinken wanneer je **Arento OS** publiek wilt lanceren.

---

## 1. Testen op echte fysieke hardware (Eerste prioriteit)
- [ ] Bouw een bootable Live ISO met `sudo ./iso/build-iso.sh` (of download de nieuwste Release-ISO).
- [ ] Schrijf de ISO naar een USB-stick met **Ventoy** of **Rufus**.
- [ ] Test op een echte laptop/pc (UEFI Secure Boot):
  - [ ] Wi-Fi, Bluetooth & geluid (PipeWire)
  - [ ] Touchpad-gebaren, schermhelderheid & batterij-laadlimiet (80%)
  - [ ] NVIDIA-driver + UEFI MOK-scherm (indien NVIDIA GPU aanwezig)
  - [ ] Dual-boot naast Windows 11 met BitLocker (zie checklist in `src/uxoobe.cpp`)
  - [ ] *(Optioneel)* ARM64-test op Raspberry Pi 5 / Apple Silicon / Snapdragon

---

## 2. Domeinnaam & Merknaam
- [ ] **Gratis merknaam-check uitvoeren** voor *"Arento OS"* in Nice-klasse 9 (software/besturingssystemen):
  - [BOIP Merkenregister (Benelux)](https://www.boip.int/nl/merkenregister)
  - [EUIPO eSearch plus (EU)](https://euipo.europa.eu/eSearch/)
- [ ] **Domein `arento-os.org` registreren** (~€10–€15/jaar bijv. Cloudflare Registrar of Porkbun) en DNSSEC inschakelen.
- [ ] Domein via DNS (CNAME / A-records) gratis koppelen aan **GitHub Pages** voor website, documentatie en APT-repository (`apt.arento-os.org`).

---

## 3. Eigen GPG-ondertekende APT-repository (voor `sudo apt upgrade`)
- [ ] Maak eenmalig lokaal een GPG-sleutel aan:
  ```bash
  gpg --full-generate-key
  gpg --armor --export-secret-keys <KEY_ID>
  ```
- [ ] Voeg de sleutel toe als **GitHub Repository Secret** (`GPG_PRIVATE_KEY` en `GPG_KEY_ID`).
- [ ] Publiceer de publieke sleutel (`arento-archive-keyring.gpg`) en gebruik [`scripts/publish-apt-repo.sh`](scripts/publish-apt-repo.sh) om bij elke release de APT-repo automatisch bij te werken.

---

## 4. Community, Governance & Financiering
- [ ] Zet **GitHub Discussions** aan in *Settings → General → Features* van de repository.
- [ ] Maak een publiek **GitHub Projects Roadmap**-bord aan en voeg het label `good first issue` toe aan toegankelijke taken.
- [ ] *(Optioneel)* Open een **Matrix**- of **Discord**-server voor gebruikers en ontwikkelaars.
- [ ] *(Optioneel)* Activeer **GitHub Sponsors** of **Open Collective** (configuratie staat al klaar in [`.github/FUNDING.yml`](.github/FUNDING.yml)).

---

## 5. Professionele Publieke Lancering
- [ ] **90-seconden demo-video** opnemen (bijv. met OBS in 1080p/4K): opstarten → Mica/Acrylic → Snap Layouts → Verkenner → Instellingen → Gaming/AI, en uploaden naar YouTube.
- [ ] **4K-perskit** samenstellen (licht & donker thema, multi-monitor, Widgets, Store & Pro Apps).
- [ ] **Publieke release plaatsen** op GitHub Releases (met `.deb`, Live ISO, `.sha256` en SPDX 2.3 SBOM).
- [ ] **Bekendmaken**:
  - [ ] Reddit: `r/linux` en `r/unixporn`
  - [ ] Hacker News (*Show HN: Arento OS — Open-source C++/Qt6 Windows 11-inspired Linux desktop*)
  - [ ] Aanmelden bij **DistroWatch** zodra de stabiele Live ISO downloadbaar is.

---

### Aanbevolen volgorde om rustig te starten
1. **Live ISO op USB-stick testen** op één echte laptop/pc.
2. **GitHub Discussions aanzetten** + eventueel **`arento-os.org` registreren**.
3. **Demo-video maken** en de eerste stabiele release delen met de community.
