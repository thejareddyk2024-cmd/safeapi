import sys
import os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'src'))

import unittest
from lexer import Lexer
from parser import Parser
from semantic import SemanticAnalyzer
from ir_generator import IRGenerator

class TestIR(unittest.TestCase):
    def test_ir_generation(self):
        source = """
        API /users
        ALLOW GET ROLE user, admin
        """
        lexer = Lexer(source)
        tokens = lexer.tokenize()
        parser = Parser(tokens)
        ast = parser.parse()

        analyzer = SemanticAnalyzer()
        analyzer.analyze(ast)

        ir_gen = IRGenerator()
        policies = ir_gen.generate(ast)

        self.assertEqual(len(policies), 2)  # user and admin
        self.assertEqual(policies[0].method, "GET")
        self.assertEqual(policies[0].path, "/users")

if __name__ == '__main__':
    unittest.main()
