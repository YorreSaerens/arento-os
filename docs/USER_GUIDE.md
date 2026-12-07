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
| `Win + Shift + T` | Tekst-extractor (OCR) |
| `Win + Alt + A` | Arento AI Context-actie |
| `F3` (in Verkenner) | Split-view aan/uit |
| `Ctrl + Z` / `Ctrl + Y` | Ongedaan maken / Opnieuw |

## Hardware-compatibiliteit
- **x86_64 (amd64)**: Volledig ondersteund op Debian 12/13 (Intel, AMD, NVIDIA met MOK-signing wizard).
- **ARM64 (aarch64)**: Ondersteunde buildprofielen voor Raspberry Pi 5, Apple Silicon (Asahi) en Snapdragon X laptops.

## Probleemoplossing
- **Logboeken bekijken**: Open *Logboeken* (`journalctl`) vanuit het Startmenu.
- **Herstelmodus**: Kies *Arento Herstelmodus (WinRE / GRUB-Btrfs)* in het GRUB-opstartmenu voor opstartreparatie of Timeshift-snapshot-herstel.
