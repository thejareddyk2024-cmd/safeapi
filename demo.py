#!/usr/bin/env python3
"""
SafeAPI Compiler Demonstration
Shows all features of the SafeAPI compiler
"""

import subprocess
import sys

def run_demo(title, command):
    print(f"\n{'='*70}")
    print(f"  {title}")
    print(f"{'='*70}")
    result = subprocess.run(command, shell=True, capture_output=True, text=True)
    print(result.stdout)
    if result.stderr:
        print(result.stderr)
    print()

def main():
    print("\n" + "="*70)
    print("  SafeAPI COMPILER DEMONSTRATION")
    print("  A DSL and Compiler for API Security Policy Enforcement")
    print("="*70)

    # Demo 1: Basic compilation
    run_demo(
        "Demo 1: Compiling Basic Policy (Python Output)",
        "python safeapi.py examples/basic.safe -v -o output/demo_basic.py"
    )

    # Demo 2: JSON output
    run_demo(
        "Demo 2: Generating JSON Configuration",
        "python safeapi.py examples/basic.safe -f json -o output/demo_basic.json"
    )

    # Demo 3: JavaScript output
    run_demo(
        "Demo 3: Generating JavaScript Middleware",
        "python safeapi.py examples/basic.safe -f javascript -o output/demo_basic.js"
    )

    # Demo 4: Conflict detection
    run_demo(
        "Demo 4: Conflict Detection (Should Fail)",
        "python safeapi.py examples/conflict.safe -v"
    )

    # Demo 5: Advanced policy
    run_demo(
        "Demo 5: Compiling Advanced Policy",
        "python safeapi.py examples/advanced.safe -o output/demo_advanced.py"
    )

    # Demo 6: Run tests
    run_demo(
        "Demo 6: Running Test Suite",
        "python -m unittest discover tests -v"
    )

    print("\n" + "="*70)
    print("  DEMONSTRATION COMPLETE")
    print("  Check the output/ directory for generated files")
    print("="*70)

if __name__ == "__main__":
    main()
