# Security Policy

## Supported Versions
| Version | Supported |
| ------- | --------- |
| `v0.19.x` / `v0.20.x` (`main`) | Yes |
| `< v0.18` | No |

## Reporting a Vulnerability (Responsible Disclosure)
If you discover a security vulnerability in **Arento OS** (privilege escalation, PAM/PIN bypass, parser memory safety, Flatpak sandbox escape, or CI/supply-chain issue):

1. **Do NOT open a public GitHub Issue.**
2. Report privately via **GitHub Security Advisories** (`Security` -> `Report a vulnerability` on `YorreSaerens/arento-os`) or encrypt your report with our project PGP key (published on every GitHub Release).
3. Include reproduction steps, affected version/commit, and impact assessment.

## Response & CVE Handling SLA
- **Acknowledgement**: within 48 hours.
- **Triage & Severity (CVSS v3.1)**: within 5 business days.
- **Coordinated Disclosure & CVE Assignment**: via GitHub CNA upon patch release.
- All releases include **SHA-256 checksums**, **SPDX 2.3 SBOM**, and **Reproducible Builds** (`SOURCE_DATE_EPOCH`).
