import sys
import os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'src'))

import unittest
from lexer import Lexer
from parser import Parser
from semantic import SemanticAnalyzer, SemanticError

class TestSemantic(unittest.TestCase):
    def test_conflict_detection(self):
        source = """
        ALLOW DELETE /users ROLE admin
        DENY DELETE /users ROLE admin
        """
        lexer = Lexer(source)
        tokens = lexer.tokenize()
        parser = Parser(tokens)
        ast = parser.parse()

        analyzer = SemanticAnalyzer()
        with self.assertRaises(SemanticError):
            analyzer.analyze(ast)

    def test_valid_policies(self):
        source = """
        API /users
        REQUIRE AUTHENTICATION
        ALLOW GET ROLE user, admin
        ALLOW POST ROLE admin
        """
        lexer = Lexer(source)
        tokens = lexer.tokenize()
        parser = Parser(tokens)
        ast = parser.parse()

        analyzer = SemanticAnalyzer()
        result = analyzer.analyze(ast)
        self.assertTrue(result)

    def test_invalid_http_method(self):
        source = """
        API /users
        ALLOW INVALID ROLE admin
        """
        lexer = Lexer(source)
        with self.assertRaises(SyntaxError):
            tokens = lexer.tokenize()
            parser = Parser(tokens)
            ast = parser.parse()

if __name__ == '__main__':
    unittest.main()
