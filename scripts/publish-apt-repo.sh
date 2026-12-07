#!/bin/bash
# SPDX-FileCopyrightText: 2026 Yorre Saerens
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds a GPG-signed APT repository for GitHub Pages / arento-os.org
set -euo pipefail
REPO_DIR="${1:-apt-repo}"
DEB_DIR="${2:-.}"
mkdir -p "${REPO_DIR}/pool/main" "${REPO_DIR}/dists/stable/main/binary-amd64"
cp -f "${DEB_DIR}"/arento-os_*.deb "${REPO_DIR}/pool/main/" 2>/dev/null || true
(cd "${REPO_DIR}" && dpkg-scanpackages --multiversion pool/main > dists/stable/main/binary-amd64/Packages)
gzip -9c "${REPO_DIR}/dists/stable/main/binary-amd64/Packages" > "${REPO_DIR}/dists/stable/main/binary-amd64/Packages.gz"
cat > "${REPO_DIR}/dists/stable/Release" <<EOF
Origin: Arento OS
Label: Arento OS Official APT Repository
Suite: stable
Codename: trixie
Architectures: amd64 arm64
Components: main
Description: Official GPG-signed APT repository for Arento OS
EOF
if [ -n "${GPG_KEY_ID:-}" ]; then
  gpg --default-key "${GPG_KEY_ID}" -abs -o "${REPO_DIR}/dists/stable/Release.gpg" "${REPO_DIR}/dists/stable/Release"
  gpg --default-key "${GPG_KEY_ID}" --clearsign -o "${REPO_DIR}/dists/stable/InRelease" "${REPO_DIR}/dists/stable/Release"
fi
echo "APT repository generated in ${REPO_DIR}"
