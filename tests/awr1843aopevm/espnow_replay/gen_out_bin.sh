#!/bin/sh
# Embed ../OUT.bin as a const (flash, not RAM) array.
cd "$(dirname "$0")/.." && xxd -i OUT.bin | sed 's/^unsigned/const unsigned/' > espnow_replay/out_bin.h
