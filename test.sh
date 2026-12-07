#!/bin/sh
cd "$(dirname "$0")" && .venv/bin/python host/tests/test_parser.py
