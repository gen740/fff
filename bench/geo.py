"""Extract floating-point tokens in document order, preserving their spelling."""
import json
import sys

with open(sys.argv[1], encoding="utf-8") as source:
    json.load(source, parse_float=print)
