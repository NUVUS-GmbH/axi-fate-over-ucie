#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
python3 -m simulation.experiments.v08_exclusive_mapping --output simulation/results/v08_exclusive_mapping
python3 -m unittest simulation.tests.test_v08_exclusive_mapping -v
