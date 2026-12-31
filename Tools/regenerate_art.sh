#!/usr/bin/env bash
# Rebuilds SourceArt and Content/Data/world.json from scratch, then checks them. Needs Python 3.13.
# Setup: python3.13 -m venv .venv && .venv/bin/pip install bpy==5.3.1 numpy scipy pillow shapely trimesh embreex manifold3d rtree networkx pygltflib
set -euo pipefail
cd "$(dirname "$0")/.."; PY=${PYTHON:-.venv/bin/python}
"$PY" Tools/make_cars.py
"$PY" -W ignore Tools/worldgen/generate.py "$(mktemp -d)/debug.npz"
"$PY" -W ignore Tools/carbuilder/cars.py
"$PY" -W ignore Tools/propbuilder/props.py
"$PY" -W ignore Tools/texturebuilder/textures.py
"$PY" -W ignore Tests/test_world.py
