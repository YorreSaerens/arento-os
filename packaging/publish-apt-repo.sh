#!/usr/bin/env bash
set -euo pipefail

# Generates a static APT repository (Packages.gz + Release) for GitHub Pages / OTA updates.
# Usage: ./packaging/publish-apt-repo.sh <deb-file> [output-dir]
DEB_FILE="${1:?Usage: $0 <path-to-arento-os.deb> [repo-out-dir]}"
REPO_OUT="${2:-./apt-repo}"

mkdir -p "${REPO_OUT}/pool/main" "${REPO_OUT}/dists/bookworm/main/binary-amd64"
cp "${DEB_FILE}" "${REPO_OUT}/pool/main/"

cd "${REPO_OUT}"
dpkg-scanpackages --multiversion --arch amd64 pool/main > dists/bookworm/main/binary-amd64/Packages
gzip -9c dists/bookworm/main/binary-amd64/Packages > dists/bookworm/main/binary-amd64/Packages.gz

rm -f dists/bookworm/Release dists/bookworm/Release.gpg dists/bookworm/InRelease
TMP_REL="$(mktemp)"
trap 'rm -f "${TMP_REL}"' EXIT

if command -v apt-ftparchive >/dev/null 2>&1; then
  apt-ftparchive \
    -o APT::FTPArchive::Release::Origin="Arento OS" \
    -o APT::FTPArchive::Release::Label="Arento OS OTA Repository" \
    -o APT::FTPArchive::Release::Suite="bookworm" \
    -o APT::FTPArchive::Release::Codename="bookworm" \
    -o APT::FTPArchive::Release::Architectures="amd64" \
    -o APT::FTPArchive::Release::Components="main" \
    -o APT::FTPArchive::Release::Description="Official OTA APT repository for Arento OS" \
    release dists/bookworm > "${TMP_REL}"
else
  {
    echo "Origin: Arento OS"
    echo "Label: Arento OS OTA Repository"
    echo "Suite: bookworm"
    echo "Codename: bookworm"
    echo "Date: $(LC_ALL=C date -Ru)"
    echo "Architectures: amd64"
    echo "Components: main"
    echo "Description: Official OTA APT repository for Arento OS"
    echo "MD5Sum:"
    (cd dists/bookworm && for f in main/binary-amd64/Packages main/binary-amd64/Packages.gz; do
      printf " %s %16d %s\n" "$(md5sum "$f" | awk '{print $1}')" "$(wc -c < "$f")" "$f"
    done)
    echo "SHA256:"
    (cd dists/bookworm && for f in main/binary-amd64/Packages main/binary-amd64/Packages.gz; do
      printf " %s %16d %s\n" "$(sha256sum "$f" | awk '{print $1}')" "$(wc -c < "$f")" "$f"
    done)
  } > "${TMP_REL}"
fi
chmod 0644 "${TMP_REL}"
mv "${TMP_REL}" dists/bookworm/Release

echo "APT repository generated at: ${REPO_OUT}"
echo "Sign Release with GPG (gpg --clearsign -o InRelease Release) before publishing."
echo "Client install snippet (replace keyring path with your published public key):"
echo "  echo 'deb [signed-by=/usr/share/keyrings/arento-archive-keyring.gpg] https://yorresaerens.github.io/arento-os/apt bookworm main' | sudo tee /etc/apt/sources.list.d/arento.list"
echo "  sudo apt update && sudo apt install -y arento-os"
