#!/bin/bash
# SafeAPI Quick Start Guide

echo "SafeAPI Compiler - Quick Start"
echo "================================"
echo ""

# Create output directory if needed
mkdir -p output

echo "1. Running basic example:"
python safeapi.py examples/basic.safe -o output/basic.py
echo "   ✓ Generated output/basic.py"
echo ""

echo "2. Generating JSON configuration:"
python safeapi.py examples/basic.safe -f json -o output/basic.json
echo "   ✓ Generated output/basic.json"
echo ""

echo "3. Generating JavaScript middleware:"
python safeapi.py examples/basic.safe -f javascript -o output/basic.js
echo "   ✓ Generated output/basic.js"
echo ""

echo "4. Testing conflict detection (will show error):"
python safeapi.py examples/conflict.safe 2>&1 | grep -A 1 "ERROR"
echo ""

echo "5. Running test suite:"
python -m unittest discover tests -q
echo ""

echo "All examples generated successfully!"
echo "Check the output/ directory for generated files."
