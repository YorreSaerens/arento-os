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
| `Win + S` of `Win + Q` | Zoeken |
| `Win + Z` | Snap Layouts openen |
| `Win + pijltoets` | Venster half scherm, kwart scherm (bv. `Win + links`, dan `Win + omhoog`), maximaliseren of minimaliseren |
| `Win + Shift + links/rechts` | Venster naar het andere beeldscherm verplaatsen (apps in een eigen proces) |
| `Win + P` | Projecteren (tweede beeldscherm) |
| `Win + spatie` | Volgende toetsenbordindeling |
| `Win + U` | Instellingen voor toegankelijkheid |
| `Win + Ctrl + Enter` | Verteller aan/uit (vereist `orca`) |
| `PrtScn` | Gebied op het scherm vastleggen |
| `Win + PrtScn` | Hele scherm opslaan in *Afbeeldingen › Schermafbeeldingen* |
| `Alt + PrtScn` | Actieve venster naar het klembord |
| `Win + Shift + S` | Knipprogramma Pro |
| `Win + Shift + T` | Tekst-extractor: selecteer een gebied, de tekst komt op het klembord (OCR) |
| `Win + Alt + A` of `Win + C` | Arento AI openen |
| `Win + H` | Spraak typen (vereist `whisper.cpp` en een model) |
| `Win + ,` | Even naar het bureaublad kijken, zolang je `Win` ingedrukt houdt |
| `Win + F` | Feedback-hub |
| `Win + Esc` | Vergrootglas sluiten |
| `Win + Ctrl + C` / `V` / `M` | Kleurfilter aan/uit / geluid / toegankelijkheid |
| `Win + Alt + R` / `G` / `K` | Opname starten of stoppen / laatste moment bewaren / microfoon dempen |
| `Ctrl + Shift + D` (in Verkenner) | Split-view aan/uit |
| `F3` of `Ctrl + E` (in Verkenner) | Zoeken |
| `Ctrl + D` (in Verkenner) | Verwijderen |
| `Ctrl + muiswiel` (in Verkenner) | Grootte van pictogrammen |
| `Ctrl + Z` / `Ctrl + Y` | Ongedaan maken / Opnieuw |
| `Ctrl + Tab`, `Ctrl + 1` t/m `9` (in Verkenner) | Van tabblad wisselen (`Ctrl + 9` is het laatste) |
| `Backspace`, `Alt + D` / `F4`, `F6`, `F11` (in Verkenner) | Vorige map, adresbalk, volgend deelvenster, volledig scherm |
| `Shift + Delete` (in Verkenner) | Definitief verwijderen, na een waarschuwing |

Apps vastmaken: klik met rechts op een app in *Alle apps* of op een knop in de taakbalk en kies *Aan Start vastmaken* of *Aan taakbalk vastmaken*.

Een bestand of map kun je vanuit Verkenner aan Start vastmaken. De mappen naast de aan/uit-knop kies je in *Instellingen › Persoonlijke instellingen › Start*.

## Beheer, back-up en telefoon
- **Systeembeheer** (in Instellingen): schijfopruiming, taakplanner, probleemoplossers, optionele onderdelen, herstelpunten, usb-apparaten en configuratiebestanden.
- **Bestandsgeschiedenis** bewaart versies van je bestanden op een externe schijf. Terugzetten kan via *Vorige versies* in Verkenner.
- **Vergrendelscherm** toont mediabediening en van welke apps er meldingen zijn, nooit de tekst. Beide kunnen uit. De schermbeveiliging stel je op dezelfde pagina in; die vergrendelt niet.
- **Telefoonkoppeling** toont meldingen en bestanden van je telefoon via KDE Connect. Het telefoonscherm vereist `scrcpy`, dat in Debian alleen via backports (contrib) te krijgen is.

## Meer uit de apps halen

- **Foto's:** in het menu Bewerken staan Rode ogen corrigeren en Achtergrond (verwijderen, vervagen of wit). Voor de achtergrond is `rembg` nodig, voor RAW-foto's het pakket `libraw-bin`.
- **Knipprogramma:** onder "…" staan Gevoelige tekst afdekken en Schermopname inkorten. Kijk na het afdekken altijd zelf na of er niets is gemist.
- **Geluidsrecorder:** klik rechts op een opname om die uit te schrijven of in een ander formaat op te slaan.
- **Terminal:** Ctrl + klik opent een webadres.
- **Klok:** Tijden vergelijken schuift alle klokken mee met een tijdstip dat je kiest.
- **Contacten:** Ophalen van een server leest een CardDAV-adresboek. Wijzigingen gaan niet terug naar de server.
- **Plaknotities:** onder "…" kies je een map die je cloudprogramma deelt tussen je computers.
- **Store:** een download kan pauzeren. Voor een kinderaccount geldt de leeftijd uit Gezin en schermtijd.

## Spraaktoegang

Zet het aan bij Instellingen, Toegankelijkheid. Er is een taalmodel voor spraakherkenning nodig. Alles blijft op je pc. Je kunt zeggen:

- "toon nummers", en daarna een cijfer van 1 tot 9 om verder in te zoomen
- "klik", "dubbelklik", "rechtsklik" of "klik op vijf"
- "scroll omlaag", "scroll omhoog", "druk op enter", "typ hallo"
- "stop met luisteren"

## Arento Gaming

Met `gamescope` en Steam geïnstalleerd staat "Arento Gaming" op het aanmeldscherm. Steam opent dan op het hele scherm. Sluit Steam af om terug te gaan.

## Hardware-compatibiliteit
- **x86_64 (amd64)**: Volledig ondersteund op Debian 12/13 (Intel, AMD, NVIDIA met MOK-signing wizard).
- **ARM64 (aarch64)**: Ondersteunde buildprofielen voor Raspberry Pi 5, Apple Silicon (Asahi) en Snapdragon X laptops.

## Probleemoplossing
- **Logboeken bekijken**: Open *Logboeken* (`journalctl`) vanuit het Startmenu.
- **Herstelmodus**: Houd `Shift` ingedrukt tijdens het opstarten voor het GRUB-menu en kies *Geavanceerde opties* › *recovery mode*. Een Timeshift-herstelpunt zet je terug in Timeshift zelf of met `sudo timeshift --restore` in een terminal.
- **Win-toetsen doen niets / foutmelding "kfmclient"**: een standaard Openbox-`rc.xml` bindt `Win + E` aan `kfmclient`. `arento-session` vervangt zo'n bestand bij de volgende aanmelding door `/etc/xdg/arento/openbox/rc.xml` (zonder Win-sneltoetsen); het oude bestand blijft bewaard als `~/.config/openbox/rc.xml.pre-arento`.
- **Geen vervaging (blur)**: picom gebruikt de GLX-backend met dual_kawase-blur alleen bij hardware-OpenGL (`mesa-utils` vereist voor de detectie). In VM's zonder 3D-versnelling valt hij veilig terug op `xrender` zonder blur. Forceer met `ARENTO_PICOM_BACKEND=xrender` of `glx` in `~/.config/arento/locale.env`.

## GNOME-achtergronddiensten
De Arento-sessie zet `XDG_CURRENT_DESKTOP=Arento` en start na het aanmelden de opstart-apps uit `~/.config/autostart` en `/etc/xdg/autostart` (aan en uit te zetten in *Instellingen › Apps › Opstarten*). Items met `OnlyShowIn=GNOME` horen daar niet bij en starten niet. Diensten zoals `tracker-miner-fs-3`, `goa-daemon` en `evolution-*` worden echter via D-Bus/systemd geactiveerd zodra een GNOME-app ze aanroept. Gebruik je geen GNOME-sessie of GNOME-apps die ze nodig hebben, dan kun je ze per gebruiker uitschakelen:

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
