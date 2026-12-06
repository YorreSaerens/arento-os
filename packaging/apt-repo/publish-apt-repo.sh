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

cat <<EOF > dists/bookworm/Release
Origin: Arento OS
Label: Arento OS APT Repository
Suite: bookworm
Codename: bookworm
Architectures: amd64
Components: main
Description: Official Arento OS Debian 12 packages
Date: $(date -Ru)
EOF

apt-ftparchive release dists/bookworm >> dists/bookworm/Release

if [ -n "${GPG_KEY}" ]; then
    gpg --default-key "${GPG_KEY}" -abs -o dists/bookworm/Release.gpg dists/bookworm/Release
    gpg --default-key "${GPG_KEY}" --clearsign -o dists/bookworm/InRelease dists/bookworm/Release
    gpg --armor --export "${GPG_KEY}" > arento-archive-keyring.gpg
    echo "Signed APT repository generated at ${OUT_DIR}"
else
    echo "Unsigned APT repository generated at ${OUT_DIR} (pass GPG key ID as 3rd arg to sign)."
fi
