#!/usr/bin/env bash
set -euo pipefail

# run_luasrcdiet.sh
# Usage: run_luasrcdiet.sh [--bin /path/to/luasrcdiet] [--outdir out/dir] <source_dir> [<source_dir>...]
# If --bin is omitted the script will attempt to find `luasrcdiet` in PATH.

print_usage() {
  cat <<EOF
Usage: $0 [--bin /path/to/luasrcdiet] [--outdir out/dir] <source_dir> [<source_dir>...]

Copies all files from the provided source directories into the output dir
preserving relative paths. If a `luasrcdiet` binary is available, .lua files
will be minified with it; otherwise .lua files are copied as-is.
EOF
}

LUASRCDIET_BIN=""
OUTDIR="env/dist/bin/caio_client_scripts"

while [[ ${1-} ]]; do
  case "$1" in
    --bin)
      shift
      LUASRCDIET_BIN="$1"
      shift
      ;;
    --outdir)
      shift
      OUTDIR="$1"
      shift
      ;;
    -h|--help)
      print_usage
      exit 0
      ;;
    --)
      shift
      break
      ;;
    -* )
      echo "Unknown option: $1" >&2; print_usage; exit 2
      ;;
    *)
      break
      ;;
  esac
done

if [ $# -lt 1 ]; then
  echo "Error: at least one <source_dir> is required" >&2
  print_usage
  exit 2
fi

if [ -z "$LUASRCDIET_BIN" ]; then
  if command -v luasrcdiet >/dev/null 2>&1; then
    LUASRCDIET_BIN=$(command -v luasrcdiet)
  else
    LUASRCDIET_BIN=""
  fi
fi

echo "run_luasrcdiet: output -> $OUTDIR"
if [ -n "$LUASRCDIET_BIN" ]; then
  echo "run_luasrcdiet: using luasrcdiet at $LUASRCDIET_BIN"
else
  echo "run_luasrcdiet: luasrcdiet not found; .lua files will be copied without minification"
fi

mkdir -p "$OUTDIR"

for SRC in "$@"; do
  if [ ! -d "$SRC" ]; then
    echo "run_luasrcdiet: skipping missing source dir: $SRC" >&2
    continue
  fi

  # find all files and process
  while IFS= read -r -d '' FILE; do
    REL=${FILE#${SRC}/}
    DST="$OUTDIR/$REL"
    mkdir -p "$(dirname "$DST")"

    case "${FILE##*.}" in
      lua)
        if [ -n "$LUASRCDIET_BIN" ] && [ -x "$LUASRCDIET_BIN" ]; then
          "$LUASRCDIET_BIN" "$FILE" -o "$DST" || cp -p "$FILE" "$DST"
        else
          cp -p "$FILE" "$DST"
        fi
        ;;
      *)
        cp -p "$FILE" "$DST"
        ;;
    esac
  done < <(find "$SRC" -type f -print0)
done

echo "run_luasrcdiet: done"
