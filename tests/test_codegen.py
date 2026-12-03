import sys
import os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'src'))

import unittest
from lexer import Lexer
from parser import Parser
from semantic import SemanticAnalyzer
from ir_generator import IRGenerator
from codegen import CodeGenerator

class TestCodegen(unittest.TestCase):
    def test_python_generation(self):
        source = """
        API /users
        REQUIRE AUTHENTICATION
        ALLOW GET ROLE admin
        """
        lexer = Lexer(source)
        tokens = lexer.tokenize()
        parser = Parser(tokens)
        ast = parser.parse()

        analyzer = SemanticAnalyzer()
        analyzer.analyze(ast)

        ir_gen = IRGenerator()
        policies = ir_gen.generate(ast)

        codegen = CodeGenerator()
        code = codegen.generate_python(policies)

        self.assertIn("def check_api_access", code)
        self.assertIn("if not is_authenticated:", code)
        self.assertIn("'admin'", code)

    def test_json_generation(self):
        source = "ALLOW GET /users ROLE user"
        lexer = Lexer(source)
        tokens = lexer.tokenize()
        parser = Parser(tokens)
        ast = parser.parse()

        analyzer = SemanticAnalyzer()
        analyzer.analyze(ast)

        ir_gen = IRGenerator()
        policies = ir_gen.generate(ast)

        codegen = CodeGenerator()
        json_output = codegen.generate_json(policies)

        self.assertIn('"policies"', json_output)
        self.assertIn('"/users"', json_output)

if __name__ == '__main__':
    unittest.main()
