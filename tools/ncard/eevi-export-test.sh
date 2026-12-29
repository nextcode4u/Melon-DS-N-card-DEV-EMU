#!/bin/bash
# WSL interop with Windows NCard.exe, mtools and dosfstools. No reader required.
set -eu
exe=$(realpath "$1")
work=$(mktemp -d "${2:?Supply a Windows-mounted scratch directory}/eevi-test.XXXXXX")
trap 'rm -r "$work"' EXIT
cd "$work"
mkdir EeviCart-Lab
for disk in dsi-lab dsi-dumps; do
    img=EeviCart-Lab/$disk.img
    truncate -s 64M "$img"
    mkfs.fat -F 16 "$img" >/dev/null
    mmd -i "$img" ::nrioFiles
    for name in nrio_data.bin nrio_fatimage_dump.bin nrio-full-001.bin udisk-map.bin nrio-full.part unrelated.bin; do
        echo "$disk $name" >"$disk-$name"
        mcopy -i "$img" "$disk-$name" "::nrioFiles/$name"
    done
    echo "SIZE 67108864" >"$img.idx"
done
sha256sum EeviCart-Lab/*.img* > before
for run in 1 2; do
    "$exe" --export-dumps
    for disk in dsi-lab dsi-dumps; do
        dest=EeviCart-Lab/$disk-export-$run
        test "$(ls -1 "$dest" | wc -l)" -eq 4
        for name in nrio_data.bin nrio_fatimage_dump.bin nrio-full-001.bin udisk-map.bin; do
            cmp "$disk-$name" "$dest/$name"
        done
    done
    sha256sum -c before
done
echo "PASS both SD images, repeat export, partial exclusion and source preservation"
