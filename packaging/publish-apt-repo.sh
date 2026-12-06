#!/usr/bin/env bash
set -euo pipefail

# Generates a static APT repository (Packages.gz + Release) for GitHub Pages / OTA updates.
# Usage: ./packaging/publish-apt-repo.sh <deb-file> [output-dir]
DEB_FILE="${1:?Usage: $0 <path-to-arento-os.deb> [repo-out-dir]}"
REPO_OUT="${2:-./apt-repo}"

mkdir -p "${REPO_OUT}/pool/main" "${REPO_OUT}/dists/bookworm/main/binary-amd64"
cp "${DEB_FILE}" "${REPO_OUT}/pool/main/"

cd "${REPO_OUT}"
dpkg-scanpackages --multiversion pool/main > dists/bookworm/main/binary-amd64/Packages
gzip -k -f dists/bookworm/main/binary-amd64/Packages

cat <<EOF > dists/bookworm/Release
Origin: Arento OS
Label: Arento OS OTA Repository
Suite: bookworm
Codename: bookworm
Architectures: amd64
Components: main
Date: $(LC_ALL=C date -Ru)
Description: Official OTA APT repository for Arento OS
EOF

echo "APT repository generated at: ${REPO_OUT}"
echo "Sign Release with GPG (gpg --clearsign -o InRelease Release) before publishing."
echo "Client install snippet (replace keyring path with your published public key):"
echo "  echo 'deb [signed-by=/usr/share/keyrings/arento-archive-keyring.gpg] https://yorresaerens.github.io/arento-os/apt bookworm main' | sudo tee /etc/apt/sources.list.d/arento.list"
echo "  sudo apt update && sudo apt install -y arento-os"
