#!/usr/bin/env python3
import sys
import argparse
from pathlib import Path

# Add src directory to path
sys.path.insert(0, str(Path(__file__).parent / 'src'))

from lexer import Lexer
from parser import Parser
from semantic import SemanticAnalyzer, SemanticError
from ir_generator import IRGenerator
from codegen import CodeGenerator

class SafeAPICompiler:
    def __init__(self):
        self.verbose = False

    def compile(self, source_code, output_format='python', output_file=None):
        try:
            # Phase 1: Lexical Analysis
            if self.verbose:
                print("Phase 1: Lexical Analysis (Tokenization)")
            lexer = Lexer(source_code)
            tokens = lexer.tokenize()

            if self.verbose:
                print(f"  Generated {len(tokens)} tokens")
                for token in tokens[:10]:  # Show first 10
                    print(f"    {token}")
                if len(tokens) > 10:
                    print(f"    ... and {len(tokens) - 10} more")

            # Phase 2: Syntax Analysis
            if self.verbose:
                print("\nPhase 2: Syntax Analysis (Parsing)")
            parser = Parser(tokens)
            ast = parser.parse()

            if self.verbose:
                print(f"  Built AST with {len(ast)} top-level nodes")

            # Phase 3: Semantic Analysis
            if self.verbose:
                print("\nPhase 3: Semantic Analysis")
            analyzer = SemanticAnalyzer()
            analyzer.analyze(ast)

            if self.verbose:
                print(f"  Detected {len(analyzer.defined_roles)} unique roles")
                print(f"  Validated {len(analyzer.defined_endpoints)} API endpoints")

            # Phase 4: IR Generation
            if self.verbose:
                print("\nPhase 4: Intermediate Representation Generation")
            ir_gen = IRGenerator()
            ir_policies = ir_gen.generate(ast)

            if self.verbose:
                print(f"  Generated {len(ir_policies)} IR policy nodes")

            # Phase 5: Code Generation
            if self.verbose:
                print(f"\nPhase 5: Code Generation ({output_format})")
            codegen = CodeGenerator()

            if output_format == 'python':
                output = codegen.generate_python(ir_policies)
            elif output_format == 'json':
                output = codegen.generate_json(ir_policies)
            elif output_format == 'javascript':
                output = codegen.generate_javascript(ir_policies)
            else:
                raise ValueError(f"Unknown output format: {output_format}")

            # Write output
            if output_file:
                with open(output_file, 'w') as f:
                    f.write(output)
                if self.verbose:
                    print(f"\n[SUCCESS] Compilation successful! Output written to {output_file}")
            else:
                print(output)

            return True

        except SemanticError as e:
            print(f"\n[ERROR] Semantic Error:\n{e}", file=sys.stderr)
            return False
        except SyntaxError as e:
            print(f"\n[ERROR] Syntax Error: {e}", file=sys.stderr)
            return False
        except Exception as e:
            print(f"\n[ERROR] Compilation Error: {e}", file=sys.stderr)
            if self.verbose:
                import traceback
                traceback.print_exc()
            return False

def main():
    parser = argparse.ArgumentParser(
        description='SafeAPI Compiler - Compile API security policies',
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  safeapi compile policy.safe -o output.py
  safeapi compile policy.safe -f json -o config.json
  safeapi compile policy.safe -f javascript -o middleware.js
        """
    )

    parser.add_argument('input', help='SafeAPI policy file (.safe)')
    parser.add_argument('-o', '--output', help='Output file path')
    parser.add_argument('-f', '--format',
                       choices=['python', 'json', 'javascript'],
                       default='python',
                       help='Output format (default: python)')
    parser.add_argument('-v', '--verbose',
                       action='store_true',
                       help='Show detailed compilation phases')

    args = parser.parse_args()

    # Read source file
    try:
        with open(args.input, 'r') as f:
            source_code = f.read()
    except FileNotFoundError:
        print(f"[ERROR] File not found: {args.input}", file=sys.stderr)
        sys.exit(1)

    # Compile
    compiler = SafeAPICompiler()
    compiler.verbose = args.verbose

    success = compiler.compile(source_code, args.format, args.output)
    sys.exit(0 if success else 1)

if __name__ == '__main__':
    main()
