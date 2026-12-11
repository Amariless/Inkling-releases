#!/usr/bin/env bash
# Writes the winget manifests for a published version, from its SHA256SUMS.txt:
#   packaging/winget/make-manifests.sh 1.3.0 [out-dir]
# Then check them (on Windows: winget validate <dir>; winget install -m <dir>)
# and open a pull request with the folder in microsoft/winget-pkgs under
# manifests/a/Amariless/Inkling/<version>/.
set -euo pipefail
ver=$1
out=${2:-packaging/winget/manifests/a/Amariless/Inkling/$ver}
base="https://github.com/Amariless/Inkling-releases/releases/download/v$ver"
sums=$(curl -fsSL "$base/SHA256SUMS.txt")
sha() { awk -v f="$1" '$2 == f || $2 == "*"f { print toupper($1) }' <<<"$sums"; }
x64=$(sha "Inkling-$ver-Windows-Setup.exe")
arm=$(sha "Inkling-$ver-Windows-ARM64-Setup.exe")
[ -n "$x64" ] || { echo "no checksum for the x64 installer" >&2; exit 1; }
mkdir -p "$out"
id=Amariless.Inkling
schema=1.10.0

cat > "$out/$id.yaml" <<YAML
# yaml-language-server: \$schema=https://aka.ms/winget-manifest.version.$schema.schema.json
PackageIdentifier: $id
PackageVersion: $ver
DefaultLocale: en-US
ManifestType: version
ManifestVersion: $schema
YAML

{
cat <<YAML
# yaml-language-server: \$schema=https://aka.ms/winget-manifest.installer.$schema.schema.json
PackageIdentifier: $id
PackageVersion: $ver
InstallerType: inno
MinimumOSVersion: 10.0.0.0
UpgradeBehavior: install
ProductCode: '{6C1C5B0E-8D9B-4B8E-9A61-3E3B2A1F7A10}_is1'
FileExtensions:
- md
- markdown
- txt
Installers:
- Architecture: x64
  InstallerUrl: $base/Inkling-$ver-Windows-Setup.exe
  InstallerSha256: $x64
YAML
if [ -n "$arm" ]; then cat <<YAML
- Architecture: arm64
  InstallerUrl: $base/Inkling-$ver-Windows-ARM64-Setup.exe
  InstallerSha256: $arm
YAML
fi
cat <<YAML
ManifestType: installer
ManifestVersion: $schema
YAML
} > "$out/$id.installer.yaml"

cat > "$out/$id.locale.en-US.yaml" <<YAML
# yaml-language-server: \$schema=https://aka.ms/winget-manifest.defaultLocale.$schema.schema.json
PackageIdentifier: $id
PackageVersion: $ver
PackageLocale: en-US
Publisher: Amariless
PublisherUrl: https://github.com/Amariless
PublisherSupportUrl: https://github.com/Amariless/Inkling-releases/issues
PackageName: Inkling
PackageUrl: https://github.com/Amariless/Inkling-releases
License: MIT
LicenseUrl: https://github.com/Amariless/Inkling-releases/blob/main/LICENSE
ShortDescription: A fast, lightweight notepad that formats Markdown as you type and never loses what you write.
Description: Inkling is a tabbed notepad that opens instantly, shows Markdown formatting as you type and saves every note as you write, so nothing is lost when you close it. Notes are plain .md or .txt files.
Moniker: inkling
Tags:
- markdown
- notepad
- notes
- text-editor
- qt
ReleaseNotesUrl: https://github.com/Amariless/Inkling-releases/releases/tag/v$ver
ManifestType: defaultLocale
ManifestVersion: $schema
YAML
echo "$out"
