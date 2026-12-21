#!/bin/sh

set -eu
cd "$(dirname "$0")"

config=Release
for arg do
    shift
    case $arg in
        --debug) config=Debug ;;
        -h|--help)
            echo "Usage: ./build.sh [--debug] [CMake configuration options...]"
            echo "Example: ./build.sh --debug -DUSE_SYSTEM_BOX2D=ON"
            exit 0 ;;
        *) set -- "$@" "$arg" ;;
    esac
done

dir="build/$config"
cmake -S . -B "$dir" -DCMAKE_BUILD_TYPE="$config" "$@"
cmake --build "$dir" --config "$config" --parallel
