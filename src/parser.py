from dataclasses import dataclass
from typing import List, Optional
from lexer import Token, TokenType

@dataclass
class ASTNode:
    pass

@dataclass
class APIEndpoint(ASTNode):
    path: str
    require_auth: bool
    rules: List['PolicyRule']

@dataclass
class PolicyRule(ASTNode):
    action: str  # ALLOW or DENY
    method: str  # GET, POST, PUT, DELETE
    path: Optional[str]  # Optional for rules within API block
    roles: List[str]

class Parser:
    def __init__(self, tokens):
        self.tokens = tokens
        self.pos = 0

    def current_token(self):
        return self.tokens[self.pos] if self.pos < len(self.tokens) else None

    def peek(self, offset=1):
        pos = self.pos + offset
        return self.tokens[pos] if pos < len(self.tokens) else None

    def advance(self):
        self.pos += 1

    def expect(self, token_type):
        token = self.current_token()
        if not token or token.type != token_type:
            raise SyntaxError(
                f"Expected {token_type}, got {token.type if token else 'EOF'} "
                f"at line {token.line if token else 'EOF'}"
            )
        self.advance()
        return token

    def parse_roles(self):
        roles = []
        while self.current_token() and self.current_token().type == TokenType.IDENTIFIER:
            roles.append(self.current_token().value)
            self.advance()
            if self.current_token() and self.current_token().type == TokenType.COMMA:
                self.advance()
        return roles

    def parse_policy_rule(self):
        action_token = self.current_token()
        if action_token.type not in [TokenType.ALLOW, TokenType.DENY]:
            raise SyntaxError(f"Expected ALLOW or DENY at line {action_token.line}")
        action = action_token.value
        self.advance()

        method_token = self.current_token()
        if method_token.type not in [TokenType.GET, TokenType.POST, TokenType.PUT, TokenType.DELETE]:
            raise SyntaxError(f"Expected HTTP method at line {method_token.line}")
        method = method_token.value
        self.advance()

        path = None
        if self.current_token() and self.current_token().type == TokenType.PATH:
            path = self.current_token().value
            self.advance()

        self.expect(TokenType.ROLE)
        roles = self.parse_roles()

        if not roles:
            raise SyntaxError(f"Expected at least one role at line {method_token.line}")

        return PolicyRule(action=action, method=method, path=path, roles=roles)

    def parse_api_block(self):
        self.expect(TokenType.API)
        path_token = self.expect(TokenType.PATH)
        path = path_token.value

        require_auth = False
        if self.current_token() and self.current_token().type == TokenType.REQUIRE:
            self.advance()
            self.expect(TokenType.AUTHENTICATION)
            require_auth = True

        rules = []
        while self.current_token() and self.current_token().type in [TokenType.ALLOW, TokenType.DENY]:
            rules.append(self.parse_policy_rule())

        return APIEndpoint(path=path, require_auth=require_auth, rules=rules)

    def parse(self):
        ast = []
        while self.current_token() and self.current_token().type != TokenType.EOF:
            if self.current_token().type == TokenType.API:
                ast.append(self.parse_api_block())
            elif self.current_token().type in [TokenType.ALLOW, TokenType.DENY]:
                ast.append(self.parse_policy_rule())
            else:
                token = self.current_token()
                raise SyntaxError(f"Unexpected token {token.type} at line {token.line}")
        return ast
