// safeapi/security_analyzer.cpp – Static security analyzer implementation.
// C++20 | SafeAPI compiler – Milestone 5

#include "security_analyzer.hpp"

#include <algorithm>
#include <format>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace safeapi {

// ===========================================================================
// Helpers
// ===========================================================================

std::string_view finding_severity_name(FindingSeverity s) {
    switch (s) {
        case FindingSeverity::Critical: return "CRITICAL";
        case FindingSeverity::High:     return "HIGH";
        case FindingSeverity::Medium:   return "MEDIUM";
        case FindingSeverity::Low:      return "LOW";
        case FindingSeverity::Info:     return "INFO";
    }
    return "UNKNOWN";
}

Finding SecurityAnalyzer::make_finding(std::string code, FindingSeverity sev,
                                        std::string title, std::string explanation,
                                        std::string remediation, SourceSpan span,
                                        bool definite) {
    Finding f;
    f.code        = std::move(code);
    f.severity    = sev;
    f.title       = std::move(title);
    f.explanation = std::move(explanation);
    f.remediation = std::move(remediation);
    f.span        = span;
    f.definite    = definite;
    return f;
}

// ---------------------------------------------------------------------------
// Finding::to_json
// ---------------------------------------------------------------------------

static std::string esc_str(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"')  o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else o += c;
    }
    return o;
}

std::string Finding::to_json() const {
    std::ostringstream o;
    o << "{\n";
    o << "  \"code\": \""       << esc_str(code)     << "\",\n";
    o << "  \"severity\": \""   << finding_severity_name(severity) << "\",\n";
    o << "  \"title\": \""      << esc_str(title)     << "\",\n";
    o << "  \"definite\": "     << (definite ? "true" : "false") << ",\n";
    if (span.start.line > 0) {
        o << "  \"line\": "     << span.start.line   << ",\n";
        o << "  \"col\": "      << span.start.column << ",\n";
    }
    o << "  \"explanation\": \"" << esc_str(explanation) << "\",\n";
    o << "  \"remediation\": \"" << esc_str(remediation) << "\"\n";
    o << "}";
    return o.str();
}


bool SecurityAnalyzer::is_auth_endpoint(const std::string& route) {
    return route.find("/login") != std::string::npos  ||
           route.find("/auth")  != std::string::npos  ||
           route.find("/signin")!= std::string::npos  ||
           route.find("/token") != std::string::npos  ||
           route.find("/oauth") != std::string::npos;
}

bool SecurityAnalyzer::is_sensitive_field_name(const std::string& name) {
    static const std::vector<std::string> kSensitive = {
        "password", "password_hash", "ssn", "social_security",
        "credit_card", "cvv", "pin", "secret", "token", "api_key",
        "private_key", "secret_key",
    };
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    for (const auto& k : kSensitive)
        if (lower.find(k) != std::string::npos) return true;
    return false;
}

bool SecurityAnalyzer::endpoint_has_allow_for_guest(
        const IRModule& mod, const std::string& route) {
    for (const auto& rule : mod.rules) {
        if (rule.action == RuleAction::ALLOW &&
            (rule.route == route ||
             // also match if the rule route overlaps (wildcard)
             route.find(rule.route.substr(0, rule.route.find_first_of(":*"))) == 0) &&
            rule.role == "guest") {
            return true;
        }
    }
    return false;
}

bool SecurityAnalyzer::route_has_any_allow(const IRModule& mod,
                                            const std::string& route) {
    for (const auto& rule : mod.rules) {
        if (rule.action == RuleAction::ALLOW && rule.route == route)
            return true;
    }
    return false;
}

// ===========================================================================
// Main entry point
// ===========================================================================

std::vector<Finding> SecurityAnalyzer::analyze(const IRModule&    mod,
                                                const PolicyGraph& graph) {
    std::vector<Finding> out;
    check_authentication(mod, graph, out);
    check_roles(mod, graph, out);
    check_rules(mod, graph, out);
    check_fields(mod, graph, out);
    check_ownership(mod, graph, out);
    check_invariants(mod, graph, out);
    check_overlaps(mod, graph, out);
    return out;
}

// ===========================================================================
// SA-AUTH: Authentication checks
// ===========================================================================

void SecurityAnalyzer::check_authentication(const IRModule& mod,
                                             const PolicyGraph& /*graph*/,
                                             std::vector<Finding>& out) {
    // SA-AUTH-001: endpoints that have ALLOW rules but no REQUIRE AUTHENTICATION
    for (const auto& ep : mod.endpoints) {
        if (ep.require_auth) continue;
        if (!route_has_any_allow(mod, ep.route)) continue;

        // Does it have sensitive-sounding words in route?
        bool looks_sensitive =
            ep.route.find("/admin")   != std::string::npos ||
            ep.route.find("/user")    != std::string::npos ||
            ep.route.find("/secret")  != std::string::npos ||
            ep.route.find("/payment") != std::string::npos ||
            ep.route.find("/account") != std::string::npos ||
            ep.route.find("/profile") != std::string::npos;

        if (looks_sensitive) {
            out.push_back(make_finding(
                "SA-AUTH-001", FindingSeverity::High,
                std::format("Missing REQUIRE AUTHENTICATION on sensitive endpoint '{}'",
                            ep.route),
                "This endpoint appears to handle sensitive operations but does not require "
                "the caller to be authenticated. Unauthenticated requests are permitted "
                "if any ALLOW rule matches.",
                "Add 'REQUIRE AUTHENTICATION' to the API block for this endpoint.",
                ep.span, true));
        }
    }

    // SA-AUTH-002: authentication endpoint with no rate limit
    for (const auto& ep : mod.endpoints) {
        if (is_auth_endpoint(ep.route) && !ep.has_rate_limit) {
            out.push_back(make_finding(
                "SA-AUTH-002", FindingSeverity::High,
                std::format("No rate limit on authentication endpoint '{}'", ep.route),
                "Authentication endpoints without rate limiting are vulnerable to "
                "brute-force attacks. An attacker can make unlimited login attempts.",
                "Add 'RATE_LIMIT N PER MINUTE' to slow down automated attacks.",
                ep.span, true));
        }
    }
}

// ===========================================================================
// SA-ROLE: Role checks
// ===========================================================================

void SecurityAnalyzer::check_roles(const IRModule& mod,
                                   const PolicyGraph& graph,
                                   std::vector<Finding>& out) {
    // SA-ROLE-002: Cycles already detected in semantic pass; note in findings
    auto cycles = graph.detect_role_cycles();
    for (const auto& cycle : cycles) {
        std::string chain;
        for (std::size_t i = 0; i < cycle.size(); ++i) {
            if (i) chain += " → ";
            chain += cycle[i];
        }
        out.push_back(make_finding(
            "SA-ROLE-002", FindingSeverity::Critical,
            std::format("Role inheritance cycle detected: {}", chain),
            "Circular role inheritance makes permission propagation undefined and can "
            "be exploited to escalate privileges unexpectedly.",
            "Remove the cyclic EXTENDS reference to break the cycle.",
            {}, true));
    }

    // SA-ROLE-001: Roles declared but never used in any rule
    std::unordered_set<std::string> roles_in_rules;
    for (const auto& rule : mod.rules)       roles_in_rules.insert(rule.role);
    for (const auto& fr   : mod.field_rules) roles_in_rules.insert(fr.role);

    for (const auto& role : mod.roles) {
        if (!roles_in_rules.count(role.name)) {
            out.push_back(make_finding(
                "SA-ROLE-001", FindingSeverity::Low,
                std::format("Role '{}' is declared but not used in any access rule",
                            role.name),
                "This role grants no permissions. If it should be active, add ALLOW/DENY "
                "rules that reference it.",
                "Either add rules that use this role or remove the declaration.",
                role.span, true));
        }
    }

    // SA-ROLE-003: Check if a low-privilege role inherits from a high-privilege role
    // Heuristic: 'admin'/'superadmin' should not be a *parent* of a lower-privilege role
    static const std::unordered_set<std::string> kPrivileged = {
        "admin", "superadmin", "root", "superuser"
    };
    for (const auto& role : mod.roles) {
        for (const auto& parent : role.extends_list) {
            if (kPrivileged.count(parent)) {
                // Who inherits from a privileged role?
                // If the child has a name that suggests lower privilege…
                if (!kPrivileged.count(role.name)) {
                    out.push_back(make_finding(
                        "SA-ROLE-003", FindingSeverity::Medium,
                        std::format("Role '{}' inherits from privileged role '{}' – "
                                    "verify this is intentional", role.name, parent),
                        "Inheriting from a high-privilege role grants all of its permissions "
                        "to the child role. Verify this is intended.",
                        "Review the EXTENDS clause. If unintended, remove it.",
                        role.span, false));
                }
            }
        }
    }
}

// ===========================================================================
// SA-RULE: Rule conflict / redundancy checks
// ===========================================================================

void SecurityAnalyzer::check_rules(const IRModule& mod,
                                   const PolicyGraph& /*graph*/,
                                   std::vector<Finding>& out) {
    // SA-RULE-001: ALLOW and DENY on same route+method+role
    std::unordered_map<std::string, std::vector<const IRRule*>> by_key;
    for (const auto& rule : mod.rules) {
        std::string key = rule.route + "|" +
                          std::string(http_method_name(rule.method)) + "|" + rule.role;
        by_key[key].push_back(&rule);
    }
    for (const auto& [key, rules] : by_key) {
        bool has_allow = false, has_deny = false;
        SourceSpan allow_span, deny_span;
        for (const auto* r : rules) {
            if (r->action == RuleAction::ALLOW) { has_allow = true; allow_span = r->span; }
            else                                { has_deny  = true; deny_span  = r->span; }
        }
        if (has_allow && has_deny) {
            // Parse key for display
            auto p1 = key.find('|'); auto p2 = key.rfind('|');
            std::string route  = key.substr(0, p1);
            std::string method = key.substr(p1 + 1, p2 - p1 - 1);
            std::string role   = key.substr(p2 + 1);
            out.push_back(make_finding(
                "SA-RULE-001", FindingSeverity::High,
                std::format("Conflicting ALLOW and DENY for role '{}' on {} {}",
                            role, method, route),
                "A DENY rule always overrides an ALLOW rule (deny-overrides semantics). "
                "The ALLOW rule is effectively dead in this configuration.",
                "Remove the ALLOW rule or revise the conditions to make the intent clear.",
                deny_span, true));
        }
    }

    // SA-RULE-003: Wildcard method (*) combined with low-privilege role
    for (const auto& rule : mod.rules) {
        if (rule.method == HttpMethod::ALL && rule.action == RuleAction::ALLOW) {
            static const std::unordered_set<std::string> kLowPriv = {
                "guest", "user", "viewer", "anonymous", "public"
            };
            if (kLowPriv.count(rule.role)) {
                out.push_back(make_finding(
                    "SA-RULE-003", FindingSeverity::High,
                    std::format("Wildcard method ALLOW * on '{}' for low-privilege role '{}'",
                                rule.route, rule.role),
                    "Granting all HTTP methods to a low-privilege role allows write "
                    "operations (POST/PUT/DELETE) which may not be intended.",
                    "Replace 'ALLOW * ...' with explicit per-method rules.",
                    rule.span, true));
            }
        }
    }

    // SA-RULE-004: Routes that appear in rules but have no endpoint declaration
    // (no REQUIRE AUTHENTICATION means no auth enforced)
    std::unordered_set<std::string> declared_ep_routes;
    for (const auto& ep : mod.endpoints)
        declared_ep_routes.insert(ep.route);

    std::unordered_set<std::string> warned;
    for (const auto& rule : mod.rules) {
        if (!declared_ep_routes.count(rule.route) && !warned.count(rule.route)) {
            warned.insert(rule.route);
            // Only warn if the route looks like it might need auth
            bool looks_sensitive =
                rule.route.find("/admin")   != std::string::npos ||
                rule.route.find("/internal")!= std::string::npos;
            if (looks_sensitive) {
                out.push_back(make_finding(
                    "SA-RULE-004", FindingSeverity::Medium,
                    std::format("No API declaration for route '{}'; "
                                "missing REQUIRE AUTHENTICATION may be unintended",
                                rule.route),
                    "Rules exist for this route but no API {} block declares it. "
                    "Without an API block, no endpoint-level controls (REQUIRE AUTHENTICATION, "
                    "RATE_LIMIT) are applied.",
                    "Add an 'API " + rule.route + " { REQUIRE AUTHENTICATION }' block.",
                    rule.span, false));
            }
        }
    }
}

// ===========================================================================
// SA-FIELD: Field-level checks
// ===========================================================================

void SecurityAnalyzer::check_fields(const IRModule& mod,
                                    const PolicyGraph& /*graph*/,
                                    std::vector<Finding>& out) {
    // Build set of sensitive fields
    std::unordered_set<std::string> sensitive_fields;
    for (const auto& res : mod.resources) {
        for (const auto& field : res.fields) {
            if (field.sensitive)
                sensitive_fields.insert(res.name + "." + field.name);
        }
    }

    // SA-FIELD-001: ALLOW FIELD for sensitive field to guest/user
    for (const auto& fr : mod.field_rules) {
        if (fr.action != RuleAction::ALLOW) continue;
        static const std::unordered_set<std::string> kLow = {
            "guest", "user", "viewer", "anonymous", "public"
        };
        if (!kLow.count(fr.role)) continue;
        for (const auto& fref : fr.fields) {
            std::string fname = fref.resource.empty() ? fref.field
                                                      : fref.resource + "." + fref.field;
            bool sens = sensitive_fields.count(fname) > 0 ||
                        is_sensitive_field_name(fref.field);
            if (sens) {
                out.push_back(make_finding(
                    "SA-FIELD-001", FindingSeverity::Critical,
                    std::format("Sensitive field '{}' is readable by low-privilege role '{}'",
                                fname, fr.role),
                    "This field contains sensitive personal or security data. Exposing it to "
                    "low-privilege roles violates the principle of least privilege and may "
                    "breach data protection regulations (GDPR, PCI-DSS, HIPAA).",
                    std::format("Add 'DENY FIELD {} ON {} FOR ROLE {}' to block access.",
                                fref.field, fr.route, fr.role),
                    fr.span, true));
            }
        }
    }

    // SA-FIELD-002: Resources with no field restrictions at all
    for (const auto& res : mod.resources) {
        bool has_field_rule = false;
        for (const auto& fr : mod.field_rules) {
            for (const auto& fref : fr.fields) {
                // Exact resource name match (e.g., "User" == "User")
                if (!fref.resource.empty() && fref.resource == res.name) {
                    has_field_rule = true; break;
                }
                // No resource qualifier: check if the field name matches any
                // field declared in this resource (e.g., ALLOW FIELD key ON ...)
                if (fref.resource.empty()) {
                    for (const auto& rf : res.fields) {
                        if (rf.name == fref.field) { has_field_rule = true; break; }
                    }
                    if (has_field_rule) break;
                }
                // Composite check: "Resource.field" starts with resource name
                if (fref.field.find(res.name + ".") == 0) {
                    has_field_rule = true; break;
                }
            }
            if (has_field_rule) break;
        }
        if (!has_field_rule && !res.fields.empty()) {
            out.push_back(make_finding(
                "SA-FIELD-002", FindingSeverity::Low,
                std::format("Resource '{}' has no field-level permission rules",
                            res.name),
                "Without ALLOW FIELD / DENY FIELD rules, all fields of this resource "
                "are implicitly accessible to any role that can reach the endpoint. "
                "This may unintentionally expose sensitive data.",
                "Add explicit ALLOW FIELD or DENY FIELD rules for each role.",
                res.span, false));
        }
    }
}

// ===========================================================================
// SA-OWN: Ownership checks
// ===========================================================================

void SecurityAnalyzer::check_ownership(const IRModule& mod,
                                       const PolicyGraph& /*graph*/,
                                       std::vector<Finding>& out) {
    // SA-OWN-001: Write rules (PUT/PATCH/DELETE) without ownership check condition
    for (const auto& rule : mod.rules) {
        if (rule.action != RuleAction::ALLOW) continue;
        bool is_write = (rule.method == HttpMethod::PUT    ||
                         rule.method == HttpMethod::PATCH  ||
                         rule.method == HttpMethod::DELETE  ||
                         rule.method == HttpMethod::ALL);
        if (!is_write) continue;

        // Is there a corresponding ownership rule for a resource that the route targets?
        bool has_ownership_resource = false;
        for (const auto& own : mod.ownership_rules) {
            // Heuristic: route contains resource name (lower-case)
            std::string rlow = own.resource;
            std::transform(rlow.begin(), rlow.end(), rlow.begin(), ::tolower);
            if (rule.route.find(rlow) != std::string::npos)
                has_ownership_resource = true;
        }

        if (has_ownership_resource && !rule.condition) {
            out.push_back(make_finding(
                "SA-OWN-001", FindingSeverity::High,
                std::format("Write rule for role '{}' on '{}' has no ownership condition",
                            rule.role, rule.route),
                "This write rule allows modifying or deleting records without verifying "
                "that the requesting user owns the target resource. Any authenticated user "
                "with this role can modify other users' data (IDOR vulnerability).",
                "Add an IF condition checking ownership, e.g., "
                "'IF request.user.id == resource.ownerId'.",
                rule.span, false));
        }
    }
}

// ===========================================================================
// SA-INV: Invariant checks
// ===========================================================================

void SecurityAnalyzer::check_invariants(const IRModule& mod,
                                        const PolicyGraph& /*graph*/,
                                        std::vector<Finding>& out) {
    if (mod.invariants.empty()) {
        // No invariants at all – this is worth noting if there are sensitive routes
        bool has_sensitive = false;
        for (const auto& ep : mod.endpoints) {
            if (ep.route.find("/admin") != std::string::npos ||
                ep.route.find("/api")   != std::string::npos)
                has_sensitive = true;
        }
        if (has_sensitive) {
            out.push_back(make_finding(
                "SA-INV-001", FindingSeverity::Low,
                "No security invariants declared",
                "Security invariants (INVARIANT blocks) allow expressing global properties "
                "that must hold for all requests. Without them, there is no compile-time "
                "guarantee about global security properties.",
                "Consider adding invariants such as "
                "'NOT (request.path.startsWith(\"/api/\") AND request.authenticated == false)'.",
                {}, false));
        }
    }
}

// ===========================================================================
// SA-OVER: Overlap checks
// ===========================================================================

void SecurityAnalyzer::check_overlaps(const IRModule& mod,
                                      const PolicyGraph& graph,
                                      std::vector<Finding>& out) {
    auto overlaps = graph.detect_overlapping_routes();
    for (const auto& [routeA, routeB] : overlaps) {
        // Find the endpoint declarations for both
        const IREndpoint* epA = mod.find_endpoint(routeA);
        const IREndpoint* epB = mod.find_endpoint(routeB);

        bool auth_mismatch = (epA && epB) && (epA->require_auth != epB->require_auth);

        if (auth_mismatch) {
            out.push_back(make_finding(
                "SA-OVER-001", FindingSeverity::High,
                std::format("Overlapping routes '{}' and '{}' have different auth requirements",
                            routeA, routeB),
                "These route patterns can match the same URL path. One requires authentication "
                "while the other does not. A request may reach the less-secure route depending "
                "on how the router evaluates pattern precedence.",
                "Ensure both routes have consistent REQUIRE AUTHENTICATION settings, "
                "or add explicit route ordering in the router.",
                epA ? epA->span : epB->span, true));
        } else {
            out.push_back(make_finding(
                "SA-OVER-001", FindingSeverity::Low,
                std::format("Routes '{}' and '{}' may overlap", routeA, routeB),
                "These route patterns can match the same URL. Rules for both patterns "
                "may apply to the same request, potentially causing unexpected behavior.",
                "Review rule ordering and consider making routes more specific.",
                {}, false));
        }
    }
}

// ===========================================================================
// Rendering
// ===========================================================================

std::string SecurityAnalyzer::render(const std::vector<Finding>& findings) {
    if (findings.empty()) return "No security findings.\n";

    std::ostringstream o;
    o << std::format("Security Analysis: {} finding(s)\n", findings.size());
    o << std::string(60, '=') << "\n";

    for (const auto& f : findings) {
        o << std::format("\n[{}] {} – {}\n",
                         finding_severity_name(f.severity), f.code, f.title);
        if (f.span.start.line > 0)
            o << std::format("  Location: line {}, col {}\n",
                             f.span.start.line, f.span.start.column);
        o << std::format("  Confidence: {}\n",
                         f.definite ? "Definite" : "Potential/Heuristic");
        o << "\n  Explanation:\n  " << f.explanation << "\n";
        if (!f.remediation.empty())
            o << "\n  Remediation:\n  " << f.remediation << "\n";
        o << "\n" << std::string(60, '-') << "\n";
    }
    return o.str();
}

std::string SecurityAnalyzer::render_json(const std::vector<Finding>& findings) {
    std::ostringstream o;
    o << "{\"findings\": [\n";
    bool first = true;
    for (const auto& f : findings) {
        if (!first) o << ",\n";
        o << "  {\n";
        o << "    \"code\": \""     << f.code     << "\",\n";
        o << "    \"severity\": \"" << finding_severity_name(f.severity) << "\",\n";
        o << "    \"title\": \""    << f.title     << "\",\n";
        o << "    \"definite\": "   << (f.definite ? "true" : "false") << ",\n";
        if (f.span.start.line > 0) {
            o << "    \"line\": "   << f.span.start.line   << ",\n";
            o << "    \"col\": "    << f.span.start.column << ",\n";
        }
        o << "    \"explanation\": \"" << f.explanation << "\",\n";
        o << "    \"remediation\": \"" << f.remediation << "\"\n";
        o << "  }";
        first = false;
    }
    o << "\n]}\n";
    return o.str();
}

} // namespace safeapi
