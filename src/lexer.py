from enum import Enum, auto
from dataclasses import dataclass

class TokenType(Enum):
    API = auto()
    REQUIRE = auto()
    AUTHENTICATION = auto()
    ALLOW = auto()
    DENY = auto()
    GET = auto()
    POST = auto()
    PUT = auto()
    DELETE = auto()
    ROLE = auto()
    IDENTIFIER = auto()
    PATH = auto()
    COMMA = auto()
    EOF = auto()

@dataclass
class Token:
    type: TokenType
    value: str
    line: int
    column: int

class Lexer:
    def __init__(self, source):
        self.source = source
        self.pos = 0
        self.line = 1
        self.column = 1
        self.tokens = []

        self.keywords = {
            'API': TokenType.API,
            'REQUIRE': TokenType.REQUIRE,
            'AUTHENTICATION': TokenType.AUTHENTICATION,
            'ALLOW': TokenType.ALLOW,
            'DENY': TokenType.DENY,
            'GET': TokenType.GET,
            'POST': TokenType.POST,
            'PUT': TokenType.PUT,
            'DELETE': TokenType.DELETE,
            'ROLE': TokenType.ROLE,
        }

    def current_char(self):
        return self.source[self.pos] if self.pos < len(self.source) else None

    def peek(self, offset=1):
        pos = self.pos + offset
        return self.source[pos] if pos < len(self.source) else None

    def advance(self):
        if self.pos < len(self.source):
            if self.source[self.pos] == '\n':
                self.line += 1
                self.column = 1
            else:
                self.column += 1
            self.pos += 1

    def skip_whitespace(self):
        while self.current_char() and self.current_char() in ' \t\n\r':
            self.advance()

    def read_path(self):
        start_col = self.column
        path = ''
        while self.current_char() and (self.current_char().isalnum() or self.current_char() in '/_-'):
            path += self.current_char()
            self.advance()
        return Token(TokenType.PATH, path, self.line, start_col)

    def read_identifier(self):
        start_col = self.column
        ident = ''
        while self.current_char() and (self.current_char().isalnum() or self.current_char() == '_'):
            ident += self.current_char()
            self.advance()

        token_type = self.keywords.get(ident.upper(), TokenType.IDENTIFIER)
        return Token(token_type, ident, self.line, start_col)

    def tokenize(self):
        while self.pos < len(self.source):
            self.skip_whitespace()

            if self.pos >= len(self.source):
                break

            char = self.current_char()

            if char == '/':
                self.tokens.append(self.read_path())
            elif char == ',':
                self.tokens.append(Token(TokenType.COMMA, ',', self.line, self.column))
                self.advance()
            elif char.isalpha():
                self.tokens.append(self.read_identifier())
            else:
                raise SyntaxError(f"Unexpected character '{char}' at line {self.line}, column {self.column}")

        self.tokens.append(Token(TokenType.EOF, '', self.line, self.column))
        return self.tokens
