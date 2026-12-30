#!/bin/bash
set -euo pipefail
mkdir -p build/{dl,src,host} dist
while read -r file url; do
    if [[ ! -f build/dl/$file ]]; then
        curl -fLsS --retry 3 "$url" -o build/dl/"$file".part
        mv build/dl/"$file"{.part,}
    fi
done < tools/sources
(cd build/dl && sha256sum -c ../../tools/SHA256SUMS)
while read -r file url; do
    name=${file%%.*}
    dest=build/src/$name
    [[ ! -e build/.$name-ready ]] || continue
    case "$file" in
        *.deb) bsdtar -xOf build/dl/"$file" 'data.tar*' | bsdtar -C build/host -xf - ;;
        gcc*) tar -xf build/dl/"$file" -C build/host ;;
        *.tar.*) mkdir -p "$dest"; tar -xf build/dl/"$file" -C "$dest" --strip-components=1 ;;
        *.zip) python3 tools/inventory.py > build/archive.txt ;;
    esac
    touch build/."$name"-ready
done < tools/sources
