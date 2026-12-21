# Arento OS — Gebruikershandleiding & Sneltoetsen

## Belangrijkste sneltoetsen
| Sneltoets | Actie |
| --- | --- |
| `Win` | Startmenu openen/sluiten |
| `Win + E` | Verkenner openen |
| `Win + I` | Instellingen openen |
| `Win + L` | Scherm vergrendelen (PIN / Biometrie) |
| `Win + V` | Klembordgeschiedenis (tekst, HTML, afbeeldingen) |
| `Win + R` | Fluent Uitvoeren-dialoog |
| `Win + Tab` | Taakweergave & Virtuele bureaubladen |
| `Win + Z` | Snap Layouts openen |
| `Win + Shift + S` | Knipprogramma Pro |
| `Win + Shift + T` | Tekst-extractor: selecteer een gebied, de tekst komt op het klembord (OCR) |
| `Win + Alt + A` | Arento AI openen |
| `F3` (in Verkenner) | Split-view aan/uit |
| `Ctrl + Z` / `Ctrl + Y` | Ongedaan maken / Opnieuw |

## Hardware-compatibiliteit
- **x86_64 (amd64)**: Volledig ondersteund op Debian 12/13 (Intel, AMD, NVIDIA met MOK-signing wizard).
- **ARM64 (aarch64)**: Ondersteunde buildprofielen voor Raspberry Pi 5, Apple Silicon (Asahi) en Snapdragon X laptops.

## Probleemoplossing
- **Logboeken bekijken**: Open *Logboeken* (`journalctl`) vanuit het Startmenu.
- **Herstelmodus**: Houd `Shift` ingedrukt tijdens het opstarten voor het GRUB-menu en kies *Geavanceerde opties* › *recovery mode*. Een Timeshift-herstelpunt zet je terug in Timeshift zelf of met `sudo timeshift --restore` in een terminal.
- **Win-toetsen doen niets / foutmelding "kfmclient"**: een standaard Openbox-`rc.xml` bindt `Win + E` aan `kfmclient`. `arento-session` vervangt zo'n bestand bij de volgende aanmelding door `/etc/xdg/arento/openbox/rc.xml` (zonder Win-sneltoetsen); het oude bestand blijft bewaard als `~/.config/openbox/rc.xml.pre-arento`.
- **Geen vervaging (blur)**: picom gebruikt de GLX-backend met dual_kawase-blur alleen bij hardware-OpenGL (`mesa-utils` vereist voor de detectie). In VM's zonder 3D-versnelling valt hij veilig terug op `xrender` zonder blur. Forceer met `ARENTO_PICOM_BACKEND=xrender` of `glx` in `~/.config/arento/locale.env`.

## GNOME-achtergronddiensten
De Arento-sessie zet `XDG_CURRENT_DESKTOP=Arento` en voert zelf geen XDG-autostart uit, dus items met `OnlyShowIn=GNOME` starten niet. Diensten zoals `tracker-miner-fs-3`, `goa-daemon` en `evolution-*` worden echter via D-Bus/systemd geactiveerd zodra een GNOME-app ze aanroept. Gebruik je geen GNOME-sessie of GNOME-apps die ze nodig hebben, dan kun je ze per gebruiker uitschakelen:

```sh
systemctl --user mask --now tracker-miner-fs-3.service tracker-extract-3.service \
    evolution-source-registry.service evolution-calendar-factory.service \
    evolution-addressbook-factory.service
# goa-daemon is puur D-Bus-geactiveerd; uitschakelen kan met een lege override:
mkdir -p ~/.local/share/dbus-1/services
ln -sf /dev/null ~/.local/share/dbus-1/services/org.gnome.OnlineAccounts.service
```

Ongedaan maken: `systemctl --user unmask <dienst>` en het symlink verwijderen. Arento maskeert deze diensten bewust niet automatisch, omdat gebruikersdiensten ook gedeeld worden met een eventuele GNOME-sessie van dezelfde gebruiker.

## Sessie & watchdog
`arento-session` herstart de shell automatisch na een crash (max. 8 keer per minuut). Een normale afsluiting (code 0) of `SIGTERM` (code 143, bv. uitloggen of `pkill arento`) beëindigt de hele sessie: dat is uitloggen, geen crash.
