#!/usr/bin/env bash
set -euo pipefail

# Generate a GPG-signed Debian APT repository (ready for GitHub Pages / static hosting)
# Usage: ./packaging/apt-repo/publish-apt-repo.sh <deb-dir> <out-repo-dir> [gpg-key-id]
DEB_DIR="${1:-.}"
OUT_DIR="${2:-./apt-repo}"
GPG_KEY="${3:-}"

mkdir -p "${OUT_DIR}/pool/main" "${OUT_DIR}/dists/bookworm/main/binary-amd64"
cp -f "${DEB_DIR}"/arento-os_*.deb "${OUT_DIR}/pool/main/"

cd "${OUT_DIR}"
dpkg-scanpackages --arch amd64 pool/main > dists/bookworm/main/binary-amd64/Packages
gzip -9c dists/bookworm/main/binary-amd64/Packages > dists/bookworm/main/binary-amd64/Packages.gz

rm -f dists/bookworm/Release dists/bookworm/Release.gpg dists/bookworm/InRelease
TMP_REL="$(mktemp)"
trap 'rm -f "${TMP_REL}"' EXIT

apt-ftparchive \
    -o APT::FTPArchive::Release::Origin="Arento OS" \
    -o APT::FTPArchive::Release::Label="Arento OS APT Repository" \
    -o APT::FTPArchive::Release::Suite="bookworm" \
    -o APT::FTPArchive::Release::Codename="bookworm" \
    -o APT::FTPArchive::Release::Architectures="amd64" \
    -o APT::FTPArchive::Release::Components="main" \
    -o APT::FTPArchive::Release::Description="Official Arento OS Debian 13 packages" \
    release dists/bookworm > "${TMP_REL}"
chmod 0644 "${TMP_REL}"
mv "${TMP_REL}" dists/bookworm/Release

if [ -n "${GPG_KEY}" ]; then
    gpg --batch --yes --default-key "${GPG_KEY}" -abs -o dists/bookworm/Release.gpg dists/bookworm/Release
    gpg --batch --yes --default-key "${GPG_KEY}" --clearsign -o dists/bookworm/InRelease dists/bookworm/Release
    gpg --batch --yes --export "${GPG_KEY}" > arento-archive-keyring.gpg
    gpg --batch --yes --armor --export "${GPG_KEY}" > arento-archive-keyring.asc
    echo "Signed APT repository generated at ${OUT_DIR}"
else
    echo "Unsigned APT repository generated at ${OUT_DIR} (pass GPG key ID as 3rd arg to sign)."
fi
