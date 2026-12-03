#pragma once
// safeapi/interpreter.hpp – Reference policy interpreter and verification engine.
// C++20 | SafeAPI compiler – Milestone 6
//
// Evaluates SafeAPI policies against concrete inputs.
// Used both as a reference for differential testing and as the bounded verifier.

#include "typed_ir.hpp"
#include "policy_graph.hpp"

#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <variant>
#include <vector>

namespace safeapi {

// ===========================================================================
// Request context – concrete input to the interpreter
// ===========================================================================

/// A single attribute key→value pair (e.g. "request.user.id" → "42").
using AttrMap = std::unordered_map<std::string, std::string>;

struct RequestContext {
    HttpMethod  method;
    std::string route;          ///< concrete URL path (may contain values: /users/42)

    // Identity (from trusted authentication context — never client-supplied)
    std::string role;           ///< authenticated role (empty = unauthenticated)
    std::string user_id;        ///< authenticated user ID

    // Resource attributes (loaded from trusted data store)
    AttrMap resource_attrs;     ///< e.g. {"ownerId": "42", "status": "active"}

    // Requested fields (for field-level decisions)
    std::vector<std::string> requested_fields;

    // Extended attributes for condition evaluation
    AttrMap extra;              ///< merged into attribute lookup

    /// Look up a dotted attribute path like "request.user.id".
    std::optional<std::string> get_attr(const std::string& path) const;

    /// Check if the route matches an IR route pattern (e.g. /users/:id).
    bool matches_route(const std::string& pattern) const;

    /// Build params from a matched route (e.g. pattern="/users/:id", route="/users/42" → {"id":"42"}).
    AttrMap extract_params(const std::string& pattern) const;
};

// ===========================================================================
// Authorization decision
// ===========================================================================

enum class AuthDecision { Allow, Deny, DefaultDeny };

struct AuthResult {
    AuthDecision decision;
    std::string  reason;            ///< human-readable explanation
    uint32_t     matched_rule_id = 0;  ///< 0 = default-deny
    std::string  matched_rule_provenance; ///< "rule#N at line:col"

    static AuthResult allow(std::string reason, uint32_t rule_id = 0);
    static AuthResult deny (std::string reason, uint32_t rule_id = 0);
    static AuthResult default_deny();
};

// ===========================================================================
// Field-level decision
// ===========================================================================

struct FieldDecision {
    std::string field;
    bool        allowed;
    std::string reason;
};

struct FieldAuthResult {
    std::vector<FieldDecision> decisions;
    bool all_allowed() const;
    bool any_denied()  const;
};

// ===========================================================================
// Reference Interpreter
// ===========================================================================

class ReferenceInterpreter {
public:
    explicit ReferenceInterpreter(const IRModule& mod) : mod_(mod) {}

    // -----------------------------------------------------------------------
    // Core evaluation
    // -----------------------------------------------------------------------

    /// Evaluate an authorization request. Fail-closed on missing context.
    AuthResult evaluate(const RequestContext& ctx) const;

    /// Evaluate field-level permissions for an already-allowed request.
    FieldAuthResult evaluate_fields(const RequestContext& ctx) const;

    /// Check a single invariant against a request context.
    bool evaluate_invariant(const IRInvariant& inv, const RequestContext& ctx) const;

    /// Check ALL declared invariants; returns list of violated invariant names.
    std::vector<std::string> check_invariants(const RequestContext& ctx) const;

    // -----------------------------------------------------------------------
    // Role helpers
    // -----------------------------------------------------------------------

    /// Return all roles a given role inherits (transitively).
    std::unordered_set<std::string> effective_roles(const std::string& role) const;

    /// Check if a role (or any ancestor) matches a rule's required role.
    bool role_matches(const std::string& ctx_role, const std::string& rule_role) const;

private:
    const IRModule& mod_;

    // Condition evaluation
    bool eval_condition(const IRCondition& cond, const RequestContext& ctx,
                        const AttrMap& params) const;

    std::optional<std::string> eval_attr(const std::string& path,
                                          const RequestContext& ctx,
                                          const AttrMap& params) const;

    // Route matching helpers
    bool route_matches(const std::string& pattern, const std::string& concrete) const;
    AttrMap extract_params(const std::string& pattern, const std::string& concrete) const;
};

// ===========================================================================
// Bounded verifier – exploration of policy invariants
// ===========================================================================

enum class VerificationStatus {
    CounterexampleFound,        ///< A concrete violation was found
    ProvenWithinModel,          ///< All explored paths satisfy the property
    NoCounterexampleFound,      ///< Exhausted bounds without finding a violation
    Unknown,                    ///< Analysis failed or was inconclusive
};

std::string_view verification_status_name(VerificationStatus s);

struct Counterexample {
    RequestContext  ctx;            ///< the concrete request that violates the property
    AuthResult      decision;       ///< what the interpreter returned
    std::string     property;       ///< which property was violated
    std::string     explanation;    ///< human-readable description
};

struct VerificationResult {
    VerificationStatus          status;
    std::string                 property;   ///< the property being verified
    std::vector<Counterexample> counterexamples;
    std::size_t                 inputs_explored = 0;
    std::string                 notes;

    std::string to_json() const;
    std::string to_text() const;
};

/// Configuration for bounded exploration.
struct VerificationBounds {
    std::size_t max_role_combinations  = 20;
    std::size_t max_route_samples      = 50;
    std::size_t max_attr_combinations  = 10;
    std::size_t max_counterexamples    = 5;

    VerificationBounds() = default;  // fixes GCC14 brace-init in default args
};

class BoundedVerifier {
public:
    explicit BoundedVerifier(const IRModule& mod,
                              const PolicyGraph& graph,
                              VerificationBounds bounds = VerificationBounds{})
        : mod_(mod), graph_(graph), interp_(mod), bounds_(bounds) {}

    // -----------------------------------------------------------------------
    // Verification properties
    // -----------------------------------------------------------------------

    /// Verify: every route that has an ALLOW rule also requires authentication
    /// (or is intentionally public), checking for counterexamples.
    VerificationResult verify_authentication_coverage() const;

    /// Verify: guest/unauthenticated role cannot perform write operations.
    VerificationResult verify_no_guest_writes() const;

    /// Verify: no role can read sensitive fields it should not have access to.
    VerificationResult verify_sensitive_field_access() const;

    /// Verify: privilege escalation — a low-privilege role cannot access
    /// admin-only endpoints (heuristic: routes containing "/admin").
    VerificationResult verify_no_privilege_escalation() const;

    /// Verify all declared INVARIANT blocks using bounded exploration.
    std::vector<VerificationResult> verify_invariants() const;

    /// Run the full verification suite and return all results.
    std::vector<VerificationResult> verify_all() const;

private:
    const IRModule&    mod_;
    const PolicyGraph& graph_;
    ReferenceInterpreter interp_;
    VerificationBounds bounds_;

    // Exploration helpers
    std::vector<RequestContext> sample_requests(const IRRule& rule) const;
    std::vector<std::string>    all_known_roles() const;

    /// The bounded request domain every property check explores:
    /// every known route × every HTTP method × every known role (including the
    /// unauthenticated role) × {resource owned by caller, resource owned by
    /// someone else}. Routes are concrete instantiations of the declared
    /// patterns, so this is a *sample* of the reachable space, not all of it.
    std::vector<RequestContext> exploration_space() const;

    /// Populate `attrs` with the trusted resource attributes a caller would see,
    /// covering every declared resource name so that `document.ownerId` and
    /// `resource.ownerId` both resolve.
    void seed_resource_attrs(AttrMap& attrs, const std::string& owner_id) const;

    /// Whether the last exploration hit `bounds_` and therefore left part of
    /// the space unexamined.
    mutable bool space_truncated_ = false;

    // Extract concrete route samples from a pattern
    std::vector<std::string> concrete_routes(const std::string& pattern) const;
};

} // namespace safeapi
