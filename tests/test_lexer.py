import sys
import os
sys.path.insert(0, os.path.join(os.path.dirname(__file__), '..', 'src'))

import unittest
from lexer import Lexer, TokenType

class TestLexer(unittest.TestCase):
    def test_basic_tokenization(self):
        source = "API /users REQUIRE AUTHENTICATION"
        lexer = Lexer(source)
        tokens = lexer.tokenize()

        self.assertEqual(tokens[0].type, TokenType.API)
        self.assertEqual(tokens[1].type, TokenType.PATH)
        self.assertEqual(tokens[1].value, "/users")
        self.assertEqual(tokens[2].type, TokenType.REQUIRE)
        self.assertEqual(tokens[3].type, TokenType.AUTHENTICATION)

    def test_policy_rule_tokenization(self):
        source = "ALLOW GET ROLE admin"
        lexer = Lexer(source)
        tokens = lexer.tokenize()

        self.assertEqual(tokens[0].type, TokenType.ALLOW)
        self.assertEqual(tokens[1].type, TokenType.GET)
        self.assertEqual(tokens[2].type, TokenType.ROLE)
        self.assertEqual(tokens[3].type, TokenType.IDENTIFIER)
        self.assertEqual(tokens[3].value, "admin")

    def test_multiple_roles(self):
        source = "ALLOW GET ROLE user, admin, moderator"
        lexer = Lexer(source)
        tokens = lexer.tokenize()

        role_tokens = [t for t in tokens if t.type == TokenType.IDENTIFIER]
        self.assertEqual(len(role_tokens), 3)
        self.assertEqual(role_tokens[0].value, "user")
        self.assertEqual(role_tokens[1].value, "admin")
        self.assertEqual(role_tokens[2].value, "moderator")

if __name__ == '__main__':
    unittest.main()
