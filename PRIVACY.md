# Privacy Policy — Arento OS

**Effective date:** 2026  
**Project:** Arento OS (GNU GPLv3, © 2026 Yorre Saerens)

## Zero Telemetry Commitment
Arento OS is built with **privacy by default**:

- **No telemetry or analytics**: Arento OS does not collect, log, or transmit usage metrics, device identifiers, crash reports, search queries, or app launch history to any remote server.
- **No mandatory cloud account**: All desktop settings, notifications, notes, and local indexes are stored strictly on your local machine (`~/.config/Arento`, `~/.local/share/arento`, `~/.cache/thumbnails`).
- **Local-first AI**: The built-in **Arento AI** assistant communicates exclusively with a local Ollama endpoint (`127.0.0.1:11434`) and executes system actions locally. No prompts leave your computer unless you explicitly configure an external endpoint.
- **Network requests initiated only by you**:
  - **Arento Store** queries Flathub (`flathub.org`) and APT repositories when you search, refresh metadata, or install/update packages.
  - **Weather widget** (optional) fetches forecast data for your chosen city.
  - **Firmware updates** (optional) query LVFS via `fwupd` only when triggered.

## Contact
- For general privacy questions, open an issue at https://github.com/YorreSaerens/arento-os/issues.
- For security vulnerabilities, **do not open a public issue** — follow [SECURITY.md](SECURITY.md) and report privately via [GitHub Security Advisories](https://github.com/YorreSaerens/arento-os/security/advisories/new).
