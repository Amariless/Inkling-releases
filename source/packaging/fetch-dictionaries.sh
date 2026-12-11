#!/usr/bin/env bash
# Downloads the Hunspell dictionaries Inkling ships with (from LibreOffice,
# pinned to one release) and their licences into <dest>.
#
#   packaging/fetch-dictionaries.sh <dest>
set -euo pipefail
dest="${1:?destination folder}"
tag="libreoffice-26.8.2.2"
base="https://raw.githubusercontent.com/LibreOffice/dictionaries/$tag"
mkdir -p "$dest/licenses"

# <folder in the repo> <file name there> <name in Inkling> <licence files…>
get() {
    local dir="$1" src="$2" name="$3"; shift 3
    for ext in aff dic; do
        curl -fsSL --retry 3 -o "$dest/$name.$ext" "$base/$dir/$src.$ext"
    done
    mkdir -p "$dest/licenses/$name"
    for f in "$@"; do
        curl -fsSL --retry 3 -o "$dest/licenses/$name/$(basename "$f")" "$base/$dir/$f"
    done
}

get en en_US en_US README_en_US.txt license.txt
get en en_GB en_GB README_en_GB.txt license.txt
get es es_ES es_ES README_hunspell_es.txt LICENSE.md GPLv3.txt LGPLv3.txt MPL-1.1.txt
get es es_MX es_MX README_hunspell_es.txt LICENSE.md GPLv3.txt LGPLv3.txt MPL-1.1.txt
get pt_BR pt_BR pt_BR README_pt_BR.txt README_en.txt
get pt_PT pt_PT pt_PT README_pt_PT.txt LICENSES.txt
get fr_FR/dictionaries fr fr_FR README_dict_fr.txt
get de de_DE_frami de_DE README_de_DE_frami.txt COPYING_GPLv2 COPYING_GPLv3
get it_IT it_IT it_IT README_it_IT.txt
echo "Dictionaries in $dest"
