from typing import List, Dict, Set
from parser import ASTNode, APIEndpoint, PolicyRule

class SemanticError(Exception):
    pass

class SemanticAnalyzer:
    def __init__(self):
        self.defined_roles = set()
        self.defined_endpoints = {}
        self.errors = []

    def analyze(self, ast: List[ASTNode]):
        # First pass: collect all roles and endpoints
        for node in ast:
            if isinstance(node, APIEndpoint):
                if node.path in self.defined_endpoints:
                    self.errors.append(f"Duplicate API endpoint: {node.path}")
                self.defined_endpoints[node.path] = node
                for rule in node.rules:
                    self.defined_roles.update(rule.roles)
            elif isinstance(node, PolicyRule):
                self.defined_roles.update(node.roles)

        # Second pass: validate rules
        for node in ast:
            if isinstance(node, APIEndpoint):
                self._validate_endpoint(node)
            elif isinstance(node, PolicyRule):
                self._validate_rule(node)

        # Check for conflicts
        self._detect_conflicts(ast)

        if self.errors:
            raise SemanticError("\n".join(self.errors))

        return True

    def _validate_endpoint(self, endpoint: APIEndpoint):
        valid_methods = {'GET', 'POST', 'PUT', 'DELETE'}

        for rule in endpoint.rules:
            if rule.method.upper() not in valid_methods:
                self.errors.append(
                    f"Invalid HTTP method '{rule.method}' for endpoint {endpoint.path}"
                )

            if rule.path and rule.path != endpoint.path:
                self.errors.append(
                    f"Rule path '{rule.path}' doesn't match endpoint path '{endpoint.path}'"
                )

    def _validate_rule(self, rule: PolicyRule):
        valid_methods = {'GET', 'POST', 'PUT', 'DELETE'}

        if rule.method.upper() not in valid_methods:
            self.errors.append(f"Invalid HTTP method '{rule.method}'")

        if not rule.path:
            self.errors.append(f"Standalone rule missing path")

    def _detect_conflicts(self, ast: List[ASTNode]):
        # Track all rules by (path, method, role) tuples
        rules_map: Dict[tuple, List[str]] = {}

        for node in ast:
            if isinstance(node, APIEndpoint):
                for rule in node.rules:
                    path = node.path
                    for role in rule.roles:
                        key = (path, rule.method.upper(), role)
                        if key not in rules_map:
                            rules_map[key] = []
                        rules_map[key].append(rule.action.upper())

            elif isinstance(node, PolicyRule):
                if node.path:
                    for role in node.roles:
                        key = (node.path, node.method.upper(), role)
                        if key not in rules_map:
                            rules_map[key] = []
                        rules_map[key].append(node.action.upper())

        # Check for conflicting ALLOW/DENY
        for (path, method, role), actions in rules_map.items():
            if 'ALLOW' in actions and 'DENY' in actions:
                self.errors.append(
                    f"Conflict detected: {path} {method} for role '{role}' "
                    f"has both ALLOW and DENY rules"
                )

            # Check for duplicate rules
            if len(actions) > len(set(actions)):
                self.errors.append(
                    f"Duplicate rule: {path} {method} for role '{role}'"
                )
