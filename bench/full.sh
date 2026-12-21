#!/bin/sh
# Current assembly experiments are selected by stage.
set -eu
exec sh bench/tune.sh schedules "$@"
