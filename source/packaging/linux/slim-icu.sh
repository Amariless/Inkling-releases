#!/usr/bin/env bash
# Replaces the ICU data library of a Qt install (30 MB, every language and
# character set there is) with one holding only what Inkling uses: sorting
# lines in its own languages. Run it on the Qt that the AppImage is built
# from, before the tests, so they check the result:
#   packaging/linux/slim-icu.sh "$QT_ROOT_DIR/lib"
# ICU is built from source in the exact version Qt was built with.
set -euo pipefail
LIB="$1"
WORK="${WORK:-$(mktemp -d)}"

data="$(cd "$LIB" && ls libicudata.so.*.* | head -1)"     # libicudata.so.73.2
version="${data#libicudata.so.}"                            # 73.2
if [ "$(wc -c < "$LIB/$data")" -lt 10000000 ]; then
    echo "ICU data in $LIB is already slim"
    exit 0
fi

# Checksums of the code and of the data sources (the code comes with the data
# already built, which cannot be filtered), from github.com/unicode-org/icu's
# SHASUM512.txt, so a changed download stops the build. A new Qt with another
# ICU needs its lines here.
declare -A SHA512=(
    [73.2-src.tgz]=76dd782db6205833f289d7eb68b60860dddfa3f614f0ba03fe7ec13117077f82109f0dc1becabcdf4c8a9c628b94478ab0a46134bdb06f4302be55f74027ce62
    [73.2-data.zip]=7f25816de4062fe79eaf350cb5230747643b9bb08c60443b4e1b2d79eb1ce3192ae9a767107171b85bda4cfc1969035ce09cebc81add0590eb4d61ca33aa0730
)
cd "$WORK"
for part in src.tgz data.zip; do
    sum="${SHA512[$version-$part]:-}"
    [ -n "$sum" ] || { echo "No checksum for ICU $version: add it to $0" >&2; exit 1; }
    file="icu4c-${version/./_}-$part"
    [ -f "$file" ] || curl -fsSL -o "$file" \
        "https://github.com/unicode-org/icu/releases/download/release-${version/./-}/$file"
    echo "$sum  $file" | sha512sum -c --quiet
done
rm -rf icu && tar xzf "icu4c-${version/./_}-src.tgz"
rm -rf icu/source/data && (cd icu/source && unzip -q "$WORK/icu4c-${version/./_}-data.zip")

# Qt uses ICU for collation (QCollator), language-specific case mapping and
# named character sets. Inkling only reads UTF-8/16 and Latin-1, which Qt
# converts by itself, so only collation and what it rests on stay.
cat > filter.json <<'JSON'
{
  "localeFilter": {
    "filterType": "language",
    "includelist": ["en", "es", "pt", "fr", "de", "it"]
  },
  "featureFilters": {
    "brkitr_dictionaries": "exclude",
    "brkitr_lstm": "exclude",
    "brkitr_adaboost": "exclude",
    "brkitr_rules": "exclude",
    "brkitr_tree": "exclude",
    "conversion_mappings": "exclude",
    "confusables": "exclude",
    "curr_tree": "exclude",
    "lang_tree": "exclude",
    "rbnf_tree": "exclude",
    "region_tree": "exclude",
    "translit": "exclude",
    "unames": "exclude",
    "unit_tree": "exclude",
    "zone_tree": "exclude"
  }
}
JSON
cd icu/source
ICU_DATA_FILTER_FILE="$WORK/filter.json" ./runConfigureICU Linux \
    --disable-samples --disable-tests --disable-extras --disable-icuio --disable-layoutex \
    --with-data-packaging=library > "$WORK/configure.log"
make -j"$(nproc)" > "$WORK/make.log" 2>&1 || { tail -30 "$WORK/make.log"; exit 1; }
strip --strip-unneeded "lib/libicudata.so.$version"
cp "lib/libicudata.so.$version" "$LIB/$data"
echo "ICU $version data: $(du -h "$LIB/$data" | cut -f1) (was 30 MB or so)"
