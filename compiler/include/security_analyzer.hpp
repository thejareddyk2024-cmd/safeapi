#pragma once
// safeapi/security_analyzer.hpp – Static security analyzer.
// C++20 | SafeAPI compiler – Milestone 5

#include "typed_ir.hpp"
#include "policy_graph.hpp"
#include "diagnostic.hpp"

#include <string>
#include <vector>

namespace safeapi {

// ===========================================================================
// Finding severity
// ===========================================================================

enum class FindingSeverity {
    Critical,   ///< definite security flaw requiring immediate attention
    High,       ///< high-confidence security problem
    Medium,     ///< likely issue; needs policy author confirmation
    Low,        ///< heuristic warning; low false-negative risk
    Info,       ///< informational observation
};

std::string_view finding_severity_name(FindingSeverity s);

// ===========================================================================
// Finding category (stable codes)
// ===========================================================================
// SA-AUTH-001  Missing authentication
// SA-AUTH-002  No rate limit on authentication endpoint
// SA-ROLE-001  Undefined / unreachable role
// SA-ROLE-002  Role inheritance cycle
// SA-ROLE-003  Privilege escalation via inheritance
// SA-RULE-001  Conflicting ALLOW+DENY for same route/method/role
// SA-RULE-002  Redundant / shadowed rule
// SA-RULE-003  Overly broad wildcard permission
// SA-RULE-004  Missing default-deny coverage
// SA-FIELD-001 Sensitive field exposed to low-privilege role
// SA-FIELD-002 No field restrictions on resource
// SA-OWN-001   Missing ownership check for write operation
// SA-INV-001   Declared invariant appears violated by a rule
// SA-OVER-001  Overlapping endpoint routes with different auth requirements
// SA-DENY-001  DENY rule that can never be reached (dead rule)

struct Finding {
    std::string     code;           ///< e.g. "SA-AUTH-001"
    FindingSeverity severity;
    std::string     title;
    std::string     explanation;
    std::string     remediation;    ///< suggested fix
    SourceSpan      span;           ///< source location (may be empty)
    bool            definite = true; ///< false = heuristic/potential

    /// Serialize this finding to a JSON object string.
    std::string to_json() const;
};

// ===========================================================================
// SecurityAnalyzer
// ===========================================================================

class SecurityAnalyzer {
public:
    explicit SecurityAnalyzer() = default;

    /// Run all security checks against the IR and graph.
    std::vector<Finding> analyze(const IRModule&     mod,
                                 const PolicyGraph&  graph);

    /// Format findings as a human-readable report.
    static std::string render(const std::vector<Finding>& findings);

    /// Format findings as JSON.
    static std::string render_json(const std::vector<Finding>& findings);

private:
    // -----------------------------------------------------------------------
    // Individual check families
    // -----------------------------------------------------------------------
    void check_authentication(const IRModule& mod, const PolicyGraph& graph,
                               std::vector<Finding>& out);
    void check_roles(const IRModule& mod, const PolicyGraph& graph,
                     std::vector<Finding>& out);
    void check_rules(const IRModule& mod, const PolicyGraph& graph,
                     std::vector<Finding>& out);
    void check_fields(const IRModule& mod, const PolicyGraph& graph,
                      std::vector<Finding>& out);
    void check_ownership(const IRModule& mod, const PolicyGraph& graph,
                         std::vector<Finding>& out);
    void check_invariants(const IRModule& mod, const PolicyGraph& graph,
                          std::vector<Finding>& out);
    void check_overlaps(const IRModule& mod, const PolicyGraph& graph,
                        std::vector<Finding>& out);

    // -----------------------------------------------------------------------
    // Helpers
    // -----------------------------------------------------------------------
    static bool endpoint_has_allow_for_guest(const IRModule& mod,
                                              const std::string& route);
    static bool is_auth_endpoint(const std::string& route);
    static bool is_sensitive_field_name(const std::string& name);
    static bool route_has_any_allow(const IRModule& mod,
                                    const std::string& route);

    static Finding make_finding(std::string code, FindingSeverity sev,
                                std::string title, std::string explanation,
                                std::string remediation, SourceSpan span,
                                bool definite = true);
};

} // namespace safeapi
