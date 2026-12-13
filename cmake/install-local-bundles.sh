#!/bin/bash
set -euo pipefail

backup_root=$1
shift
sources=("$1" "$2" "$3")
destinations=("$4" "$5" "$6")
staging=("" "" "")
committing=false
committed=false

cleanup() {
    local result=$? i keep_staging=false
    trap - EXIT
    if [[ $committing == true && $committed == false ]]; then
        for i in 0 1 2; do
            [[ -n ${staging[i]} ]] || continue
            destination=${destinations[i]}
            name=$(basename "$destination")
            if [[ ! -e ${staging[i]}/new/$name && -e $destination ]]; then
                mv "$destination" "${staging[i]}/new/" || keep_staging=true
            fi
            previous="${staging[i]}/previous/$name"
            if [[ -e $previous || -L $previous ]]; then
                if [[ -e $destination || -L $destination ]]; then
                    keep_staging=true
                else
                    mv "$previous" "$destination" || keep_staging=true
                fi
            fi
        done
    fi
    for path in "${staging[@]}"; do
        [[ -n $path ]] || continue
        if [[ $keep_staging == true ]]; then
            printf 'Local install rollback needs attention. Staged bundles: %s\n' "$path" >&2
        else
            rm -rf -- "$path"
        fi
    done
    exit "$result"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

backup=
for i in 0 1 2; do
    source=${sources[i]}
    destination=${destinations[i]}
    if [[ -d $destination && ! -L $destination ]] &&
       /usr/bin/codesign --verify --deep --strict "$destination" 2>/dev/null &&
       /usr/bin/diff -qr "$source" "$destination" >/dev/null; then
        printf 'Already current: %s\n' "$destination"
        continue
    fi

    parent=$(dirname "$destination")
    mkdir -p "$parent"
    staging[i]=$(mktemp -d "$parent/.u110-stage.XXXXXX")
    mkdir "${staging[i]}/new" "${staging[i]}/previous"
    /usr/bin/ditto --norsrc --noextattr "$source" "${staging[i]}/new/$(basename "$destination")"
    /usr/bin/codesign --verify --deep --strict "${staging[i]}/new/$(basename "$destination")"

    if [[ -e $destination || -L $destination ]]; then
        if [[ -z $backup ]]; then
            mkdir -p "$backup_root"
            backup=$(mktemp -d "$backup_root/previous.XXXXXX")
        fi
        /usr/bin/ditto --norsrc --noextattr "$destination" "$backup/$(basename "$destination")"
    fi
done

committing=true
for i in 0 1 2; do
    [[ -n ${staging[i]} ]] || continue
    destination=${destinations[i]}
    if [[ -e $destination || -L $destination ]]; then
        mv "$destination" "${staging[i]}/previous/"
    fi
    mv "${staging[i]}/new/$(basename "$destination")" "$destination"
    /usr/bin/codesign --verify --deep --strict "$destination"
    printf 'Installed: %s\n' "$destination"
done
committed=true
if [[ -n $backup ]]; then
    printf 'Previous bundles saved in %s\n' "$backup"
fi
