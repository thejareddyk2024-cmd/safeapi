import sys
import os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'src'))

import unittest
from lexer import Lexer
from parser import Parser, APIEndpoint, PolicyRule

class TestParser(unittest.TestCase):
    def test_parse_api_block(self):
        source = """
        API /users
        REQUIRE AUTHENTICATION
        ALLOW GET ROLE admin
        """
        lexer = Lexer(source)
        tokens = lexer.tokenize()
        parser = Parser(tokens)
        ast = parser.parse()

        self.assertEqual(len(ast), 1)
        self.assertIsInstance(ast[0], APIEndpoint)
        self.assertEqual(ast[0].path, "/users")
        self.assertTrue(ast[0].require_auth)
        self.assertEqual(len(ast[0].rules), 1)

    def test_parse_multiple_rules(self):
        source = """
        API /posts
        ALLOW GET ROLE user, admin
        ALLOW POST ROLE admin
        """
        lexer = Lexer(source)
        tokens = lexer.tokenize()
        parser = Parser(tokens)
        ast = parser.parse()

        self.assertEqual(len(ast[0].rules), 2)
        self.assertEqual(ast[0].rules[0].method, "GET")
        self.assertEqual(ast[0].rules[1].method, "POST")

    def test_parse_standalone_rule(self):
        source = "ALLOW DELETE /users ROLE admin"
        lexer = Lexer(source)
        tokens = lexer.tokenize()
        parser = Parser(tokens)
        ast = parser.parse()

        self.assertEqual(len(ast), 1)
        self.assertIsInstance(ast[0], PolicyRule)
        self.assertEqual(ast[0].path, "/users")

if __name__ == '__main__':
    unittest.main()
