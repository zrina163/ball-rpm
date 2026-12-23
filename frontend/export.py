"""Ponovno generiraj podatke simulacije samo kad se promijeni Python model."""
import json
import os
import sys
from pathlib import Path

FRONTEND = Path(__file__).resolve().parent
PROJECT = FRONTEND.parent
# Izvorni calculate_parameters.py traži params u trenutnoj radnoj mapi.
os.chdir(PROJECT)
sys.path.insert(0, str(PROJECT))
from calculate_parameters import create_params_message
from generate_antipodal_loop import generate_surely_valid_antipodal_loop

parameters = {}
for milligravity in range(10, 101):
    parameters[milligravity] = create_params_message(milligravity / 1000)

loops = []
for seed in range(48):
    path = generate_surely_valid_antipodal_loop([0, 0, -1], 32, seed)
    loops.append(path)

output = FRONTEND / "public/data/simulation.json"
output.write_text(json.dumps({"params": parameters, "loops": loops}), encoding="utf-8")
print(output)
