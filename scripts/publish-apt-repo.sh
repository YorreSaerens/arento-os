#!/bin/bash
# SPDX-FileCopyrightText: 2026 Yorre Saerens
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds a GPG-signed APT repository for GitHub Pages / arento-os.org
set -euo pipefail
REPO_DIR="${1:-apt-repo}"
DEB_DIR="${2:-.}"
mkdir -p "${REPO_DIR}/pool/main" \
         "${REPO_DIR}/dists/stable/main/binary-amd64" \
         "${REPO_DIR}/dists/stable/main/binary-arm64"
cp -f "${DEB_DIR}"/arento-os_*.deb "${REPO_DIR}/pool/main/" 2>/dev/null || true

(
  cd "${REPO_DIR}"
  for arch in amd64 arm64; do
    dpkg-scanpackages --multiversion --arch "${arch}" pool/main > "dists/stable/main/binary-${arch}/Packages"
    gzip -9c "dists/stable/main/binary-${arch}/Packages" > "dists/stable/main/binary-${arch}/Packages.gz"
  done

  rm -f dists/stable/Release dists/stable/Release.gpg dists/stable/InRelease
  TMP_REL="$(mktemp)"
  trap 'rm -f "${TMP_REL}"' EXIT

  if command -v apt-ftparchive >/dev/null 2>&1; then
    apt-ftparchive \
      -o APT::FTPArchive::Release::Origin="Arento OS" \
      -o APT::FTPArchive::Release::Label="Arento OS Official APT Repository" \
      -o APT::FTPArchive::Release::Suite="stable" \
      -o APT::FTPArchive::Release::Codename="trixie" \
      -o APT::FTPArchive::Release::Architectures="amd64 arm64" \
      -o APT::FTPArchive::Release::Components="main" \
      -o APT::FTPArchive::Release::Description="Official GPG-signed APT repository for Arento OS" \
      release dists/stable > "${TMP_REL}"
  else
    {
      echo "Origin: Arento OS"
      echo "Label: Arento OS Official APT Repository"
      echo "Suite: stable"
      echo "Codename: trixie"
      echo "Date: $(LC_ALL=C date -Ru)"
      echo "Architectures: amd64 arm64"
      echo "Components: main"
      echo "Description: Official GPG-signed APT repository for Arento OS"
      echo "MD5Sum:"
      (cd dists/stable && for f in main/binary-amd64/Packages main/binary-amd64/Packages.gz main/binary-arm64/Packages main/binary-arm64/Packages.gz; do
        printf " %s %16d %s\n" "$(md5sum "$f" | awk '{print $1}')" "$(wc -c < "$f")" "$f"
      done)
      echo "SHA256:"
      (cd dists/stable && for f in main/binary-amd64/Packages main/binary-amd64/Packages.gz main/binary-arm64/Packages main/binary-arm64/Packages.gz; do
        printf " %s %16d %s\n" "$(sha256sum "$f" | awk '{print $1}')" "$(wc -c < "$f")" "$f"
      done)
    } > "${TMP_REL}"
  fi
  chmod 0644 "${TMP_REL}"
  mv "${TMP_REL}" dists/stable/Release
)

if [ -n "${GPG_KEY_ID:-}" ]; then
  gpg --batch --yes --default-key "${GPG_KEY_ID}" -abs -o "${REPO_DIR}/dists/stable/Release.gpg" "${REPO_DIR}/dists/stable/Release"
  gpg --batch --yes --default-key "${GPG_KEY_ID}" --clearsign -o "${REPO_DIR}/dists/stable/InRelease" "${REPO_DIR}/dists/stable/Release"
  gpg --batch --yes --export "${GPG_KEY_ID}" > "${REPO_DIR}/arento-archive-keyring.gpg"
  gpg --batch --yes --armor --export "${GPG_KEY_ID}" > "${REPO_DIR}/arento-archive-keyring.asc"
fi
echo "APT repository generated in ${REPO_DIR}"
