from dataclasses import dataclass
from typing import List
from parser import ASTNode, APIEndpoint, PolicyRule

@dataclass
class IRPolicy:
    path: str
    method: str
    role: str
    action: str  # ALLOW or DENY
    require_auth: bool

class IRGenerator:
    def __init__(self):
        self.policies = []

    def generate(self, ast: List[ASTNode]) -> List[IRPolicy]:
        for node in ast:
            if isinstance(node, APIEndpoint):
                self._process_endpoint(node)
            elif isinstance(node, PolicyRule):
                self._process_standalone_rule(node)
        return self.policies

    def _process_endpoint(self, endpoint: APIEndpoint):
        for rule in endpoint.rules:
            for role in rule.roles:
                policy = IRPolicy(
                    path=endpoint.path,
                    method=rule.method.upper(),
                    role=role,
                    action=rule.action.upper(),
                    require_auth=endpoint.require_auth
                )
                self.policies.append(policy)

    def _process_standalone_rule(self, rule: PolicyRule):
        if not rule.path:
            return

        for role in rule.roles:
            policy = IRPolicy(
                path=rule.path,
                method=rule.method.upper(),
                role=role,
                action=rule.action.upper(),
                require_auth=False
            )
            self.policies.append(policy)
