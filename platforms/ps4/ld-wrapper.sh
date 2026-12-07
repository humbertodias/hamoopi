#!/bin/bash
# CMake probes pass -Wl, options. OpenOrbis links with ld.lld, which rejects
# the -Wl, prefix. Split those options and forward the rest unchanged.
args=()
for arg in "$@"; do
    if [[ "$arg" == -Wl,* ]]; then
        IFS=',' read -r -a parts <<< "${arg#-Wl,}"
        for part in "${parts[@]}"; do
            args+=("$part")
        done
    else
        args+=("$arg")
    fi
done
exec ld.lld "${args[@]}"
