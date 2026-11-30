#!/usr/bin/env bash
set -euo pipefail

sources=$(mktemp --suffix=.list)
trap 'rm -f "$sources"' EXIT
chmod 644 "$sources"
apt_options=(
    -o "Dir::Etc::sourcelist=$sources"
    -o Dir::Etc::sourceparts=-
    -o Acquire::Languages=none
    -o Acquire::Retries=0
    -o Acquire::http::Timeout=15
    -o Acquire::https::Timeout=15
)

# Try a complete, signed Ubuntu archive at a time. Finish downloading the
# dependency set before running dpkg so a mirror failure can safely be retried.
mirrors=(
    https://azure.archive.ubuntu.com/ubuntu
    https://mirrors.edge.kernel.org/ubuntu
    https://archive.ubuntu.com/ubuntu
)
for mirror in "${mirrors[@]}"; do
    printf 'deb [signed-by=/usr/share/keyrings/ubuntu-archive-keyring.gpg] %s %s main restricted universe multiverse\n' \
        "$mirror" noble "$mirror" noble-updates "$mirror" noble-security > "$sources"
    echo "Installing Ubuntu dependencies from $mirror"
    if sudo timeout --verbose 75s apt-get "${apt_options[@]}" -o APT::Update::Error-Mode=any update &&
       sudo timeout --verbose 180s apt-get "${apt_options[@]}" install -y --download-only "$@"
    then
        sudo apt-get "${apt_options[@]}" install -y --no-download "$@"
        exit
    fi
    echo "::warning::Ubuntu package download failed from $mirror"
done

echo "::error::All Ubuntu mirrors failed to provide the CI dependencies"
exit 1
