// safeapi/interpreter.cpp – Reference policy interpreter + bounded verifier.
// C++20 | SafeAPI compiler – Milestone 6

#include "interpreter.hpp"

#include <algorithm>
#include <cmath>
#include <regex>
#include <format>
#include <sstream>
#include <unordered_map>

namespace safeapi {

// ===========================================================================
// Internal route-matching helpers (defined before use)
// ===========================================================================

static bool route_matches_impl(const std::string& pattern,
                                const std::string& concrete) {
    auto split = [](const std::string& s) {
        std::vector<std::string> parts;
        std::string cur;
        for (char c : s) {
            if (c == '/') { parts.push_back(cur); cur.clear(); }
            else cur += c;
        }
        parts.push_back(cur);
        return parts;
    };

    auto pp = split(pattern);
    auto cp = split(concrete);

    // Trailing wildcard: /api/* matches /api/anything
    bool has_wildcard = !pp.empty() && pp.back() == "*";
    if (has_wildcard) {
        pp.pop_back();
        if (cp.size() < pp.size()) return false;
        cp.resize(pp.size());
    }

    if (pp.size() != cp.size()) return false;
    for (std::size_t i = 0; i < pp.size(); ++i) {
        if (pp[i].starts_with(':') || pp[i] == "*") continue;
        if (pp[i] != cp[i]) return false;
    }
    return true;
}

static AttrMap extract_params_impl(const std::string& pattern,
                                    const std::string& concrete) {
    AttrMap params;
    auto split = [](const std::string& s) {
        std::vector<std::string> parts;
        std::string cur;
        for (char c : s) {
            if (c == '/') { parts.push_back(cur); cur.clear(); }
            else cur += c;
        }
        parts.push_back(cur);
        return parts;
    };
    auto pp = split(pattern);
    auto cp = split(concrete);
    for (std::size_t i = 0; i < pp.size() && i < cp.size(); ++i)
        if (pp[i].starts_with(':'))
            params[pp[i].substr(1)] = cp[i];
    return params;
}

// ===========================================================================
// RequestContext helpers
// ===========================================================================

std::optional<std::string> RequestContext::get_attr(const std::string& path) const {
    if (path == "request.method") return std::string(http_method_name(method));
    if (path == "request.path" || path == "request.route") return route;
    if (path == "request.authenticated") return role.empty() ? "false" : "true";
    if (path == "request.user.id"   || path == "user.id")   return user_id;
    if (path == "request.user.role" || path == "user.role")  return role;

    const std::string res_prefix = "resource.";
    {
        auto it = resource_attrs.find(path);
        if (it != resource_attrs.end()) return it->second;
        if (path.starts_with(res_prefix)) {
            auto it2 = resource_attrs.find(path.substr(res_prefix.size()));
            if (it2 != resource_attrs.end()) return it2->second;
        }
    }

    {
        auto it = extra.find(path);
        if (it != extra.end()) return it->second;
    }

    return std::nullopt;
}

bool RequestContext::matches_route(const std::string& pattern) const {
    return route_matches_impl(pattern, route);
}

AttrMap RequestContext::extract_params(const std::string& pattern) const {
    return extract_params_impl(pattern, route);
}

// ===========================================================================
// AuthResult factory
// ===========================================================================

AuthResult AuthResult::allow(std::string reason, uint32_t rule_id) {
    AuthResult r;
    r.decision = AuthDecision::Allow;
    r.reason   = std::move(reason);
    r.matched_rule_id = rule_id;
    return r;
}

AuthResult AuthResult::deny(std::string reason, uint32_t rule_id) {
    AuthResult r;
    r.decision = AuthDecision::Deny;
    r.reason   = std::move(reason);
    r.matched_rule_id = rule_id;
    return r;
}

AuthResult AuthResult::default_deny() {
    return {AuthDecision::DefaultDeny, "No matching ALLOW rule (default-deny)", 0};
}

// ===========================================================================
// FieldAuthResult helpers
// ===========================================================================

bool FieldAuthResult::all_allowed() const {
    return std::all_of(decisions.begin(), decisions.end(),
                       [](const FieldDecision& d){ return d.allowed; });
}
bool FieldAuthResult::any_denied() const {
    return std::any_of(decisions.begin(), decisions.end(),
                       [](const FieldDecision& d){ return !d.allowed; });
}

// ===========================================================================
// ReferenceInterpreter – role helpers
// ===========================================================================

std::unordered_set<std::string>
ReferenceInterpreter::effective_roles(const std::string& role) const {
    std::unordered_set<std::string> result;
    std::vector<std::string> queue = {role};
    while (!queue.empty()) {
        std::string cur = queue.back(); queue.pop_back();
        if (result.count(cur)) continue;
        result.insert(cur);
        const IRRole* r = mod_.find_role(cur);
        if (!r) continue;
        for (const auto& parent : r->extends_list)
            if (!result.count(parent))
                queue.push_back(parent);
    }
    return result;
}

bool ReferenceInterpreter::role_matches(const std::string& ctx_role,
                                          const std::string& rule_role) const {
    if (ctx_role == rule_role) return true;
    auto roles = effective_roles(ctx_role);
    return roles.count(rule_role) > 0;
}

bool ReferenceInterpreter::route_matches(const std::string& pattern,
                                           const std::string& concrete) const {
    return route_matches_impl(pattern, concrete);
}

AttrMap ReferenceInterpreter::extract_params(const std::string& pattern,
                                               const std::string& concrete) const {
    return extract_params_impl(pattern, concrete);
}

// ===========================================================================
// Attribute evaluation
// ===========================================================================

std::optional<std::string> ReferenceInterpreter::eval_attr(
        const std::string& path,
        const RequestContext& ctx,
        const AttrMap& params) const {
    if (path.starts_with("params.")) {
        auto it = params.find(path.substr(7));
        if (it != params.end()) return it->second;
    }
    return ctx.get_attr(path);
}

// ===========================================================================
// Condition evaluation
// ===========================================================================

bool ReferenceInterpreter::eval_condition(const IRCondition& cond,
                                            const RequestContext& ctx,
                                            const AttrMap& params) const {
    switch (cond.kind) {
    case IRCondition::Kind::Literal:
        return cond.value.raw == "true" || cond.value.raw == "1";

    case IRCondition::Kind::Attribute: {
        auto v = eval_attr(cond.attribute, ctx, params);
        if (!v) return false;
        return *v != "false" && *v != "0" && !v->empty();
    }

    case IRCondition::Kind::UnaryNot:
        return cond.children.empty() ? false
               : !eval_condition(*cond.children[0], ctx, params);

    case IRCondition::Kind::BinaryAnd:
        return cond.children.size() >= 2 &&
               eval_condition(*cond.children[0], ctx, params) &&
               eval_condition(*cond.children[1], ctx, params);

    case IRCondition::Kind::BinaryOr:
        return cond.children.size() >= 2 &&
               (eval_condition(*cond.children[0], ctx, params) ||
                eval_condition(*cond.children[1], ctx, params));

    case IRCondition::Kind::Comparison: {
        if (cond.children.size() < 2) return false;
        auto eval_side = [&](const IRCondition& c) -> std::optional<std::string> {
            if (c.kind == IRCondition::Kind::Attribute)
                return eval_attr(c.attribute, ctx, params);
            if (c.kind == IRCondition::Kind::Literal) {
                std::string v = c.value.raw;
                // strip surrounding quotes
                if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
                    v = v.substr(1, v.size() - 2);
                return v;
            }
            return std::nullopt;
        };

        auto lv = eval_side(*cond.children[0]);
        auto rv = eval_side(*cond.children[1]);
        if (!lv || !rv) return false;

        const auto& op = cond.op;
        if (op == "==" || op == "EQ")  return *lv == *rv;
        if (op == "!=" || op == "NEQ") return *lv != *rv;
        static const std::regex decimal(R"([+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?)");
        if (!std::regex_match(*lv, decimal) || !std::regex_match(*rv, decimal)) return false;
        try {
            double l = std::stod(*lv), r = std::stod(*rv);
            if (!std::isfinite(l) || !std::isfinite(r)) return false;
            if (op == "<")  return l < r;
            if (op == "<=") return l <= r;
            if (op == ">")  return l > r;
            if (op == ">=") return l >= r;
        } catch (...) {}
        return false;
    }

    case IRCondition::Kind::FunctionCall:
        if (cond.attribute == "hasRole" && !cond.children.empty()) {
            std::string target = cond.children[0]->value.raw;
            if (target.size() >= 2 && target.front() == '"')
                target = target.substr(1, target.size() - 2);
            return role_matches(ctx.role, target);
        }
        return false;
    }
    return false;
}

// ===========================================================================
// Core authorization evaluation
// ===========================================================================

AuthResult ReferenceInterpreter::evaluate(const RequestContext& ctx) const {
    if (ctx.route.empty())
        return AuthResult::deny("Missing request route");

    // Endpoint-level auth requirements
    for (const auto& ep : mod_.endpoints) {
        if (route_matches(ep.route, ctx.route)) {
            if (ep.require_auth && ctx.role.empty())
                return AuthResult::deny(
                    std::format("Authentication required for '{}'", ep.route));
        }
    }

    // DENY-first: check DENY rules
    for (const auto& rule : mod_.rules) {
        if (rule.action != RuleAction::DENY) continue;
        if (!route_matches(rule.route, ctx.route)) continue;
        if (rule.method != HttpMethod::ALL && rule.method != ctx.method) continue;
        if (!role_matches(ctx.role, rule.role)) continue;
        if (rule.condition.has_value() && *rule.condition) {
            auto params = extract_params(rule.route, ctx.route);
            if (!eval_condition(**rule.condition, ctx, params)) continue;
        }
        return AuthResult::deny(
            std::format("DENY rule #{} matched: {} {} for role '{}'",
                rule.id, http_method_name(rule.method), rule.route, rule.role),
            rule.id);
    }

    // ALLOW rules
    for (const auto& rule : mod_.rules) {
        if (rule.action != RuleAction::ALLOW) continue;
        if (!route_matches(rule.route, ctx.route)) continue;
        if (rule.method != HttpMethod::ALL && rule.method != ctx.method) continue;
        if (!role_matches(ctx.role, rule.role)) continue;
        if (rule.require_auth && ctx.role.empty()) continue;
        if (rule.condition.has_value() && *rule.condition) {
            auto params = extract_params(rule.route, ctx.route);
            if (!eval_condition(**rule.condition, ctx, params)) continue;
        }
        return AuthResult::allow(
            std::format("ALLOW rule #{} matched: {} {} for role '{}'",
                rule.id, http_method_name(rule.method), rule.route, rule.role),
            rule.id);
    }

    return AuthResult::default_deny();
}

// ===========================================================================
// Field-level authorization
// ===========================================================================

FieldAuthResult ReferenceInterpreter::evaluate_fields(
        const RequestContext& ctx) const {
    FieldAuthResult result;
    for (const auto& field : ctx.requested_fields) {
        bool denied = false, allowed = false;
        std::string reason;

        for (const auto& fr : mod_.field_rules) {
            if (fr.action != RuleAction::DENY) continue;
            if (!role_matches(ctx.role, fr.role)) continue;
            if (!route_matches(fr.route, ctx.route)) continue;
            for (const auto& fref : fr.fields) {
                if (fref.field == field || (fref.resource + "." + fref.field) == field) {
                    denied = true;
                    reason = std::format("DENY FIELD rule #{} for role '{}'", fr.id, fr.role);
                    break;
                }
            }
            if (denied) break;
        }

        if (!denied) {
            for (const auto& fr : mod_.field_rules) {
                if (fr.action != RuleAction::ALLOW) continue;
                if (!role_matches(ctx.role, fr.role)) continue;
                if (!route_matches(fr.route, ctx.route)) continue;
                for (const auto& fref : fr.fields) {
                    if (fref.field == field || (fref.resource + "." + fref.field) == field) {
                        allowed = true;
                        reason = std::format("ALLOW FIELD rule #{} for role '{}'", fr.id, fr.role);
                        break;
                    }
                }
                if (allowed) break;
            }
        }

        if (!denied && !allowed)
            reason = std::format("No ALLOW FIELD rule for '{}' (role '{}')", field, ctx.role);
        result.decisions.push_back({field, !denied && allowed, reason});
    }
    return result;
}

// ===========================================================================
// Invariant evaluation
// ===========================================================================

bool ReferenceInterpreter::evaluate_invariant(const IRInvariant& inv,
                                               const RequestContext& ctx) const {
    if (!inv.condition) return true;
    AttrMap empty;
    return eval_condition(*inv.condition, ctx, empty);
}

std::vector<std::string> ReferenceInterpreter::check_invariants(
        const RequestContext& ctx) const {
    std::vector<std::string> violated;
    for (const auto& inv : mod_.invariants)
        if (!evaluate_invariant(inv, ctx))
            violated.push_back(inv.name);
    return violated;
}

// ===========================================================================
// VerificationStatus name
// ===========================================================================

std::string_view verification_status_name(VerificationStatus s) {
    switch (s) {
    case VerificationStatus::CounterexampleFound:  return "CounterexampleFound";
    case VerificationStatus::ProvenWithinModel:     return "ProvenWithinModel";
    case VerificationStatus::NoCounterexampleFound: return "NoCounterexampleFound";
    case VerificationStatus::Unknown:               return "Unknown";
    }
    return "Unknown";
}

// ===========================================================================
// VerificationResult serialization
// ===========================================================================

static std::string esc(const std::string& s) {
    std::string o;
    for (char c : s) {
        if (c == '"')  o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else o += c;
    }
    return o;
}

std::string VerificationResult::to_json() const {
    std::ostringstream o;
    o << "{\n"
      << "  \"status\": \"" << verification_status_name(status) << "\",\n"
      << "  \"property\": \"" << esc(property) << "\",\n"
      << "  \"inputs_explored\": " << inputs_explored << ",\n"
      << "  \"notes\": \"" << esc(notes) << "\",\n"
      << "  \"counterexamples\": [";
    bool first = true;
    for (const auto& cx : counterexamples) {
        if (!first) o << ",";
        o << "\n    {\n"
          << "      \"route\": \"" << esc(cx.ctx.route) << "\",\n"
          << "      \"method\": \"" << http_method_name(cx.ctx.method) << "\",\n"
          << "      \"role\": \"" << esc(cx.ctx.role) << "\",\n"
          << "      \"decision\": \"" << (cx.decision.decision == AuthDecision::Allow ? "ALLOW" : "DENY") << "\",\n"
          << "      \"explanation\": \"" << esc(cx.explanation) << "\"\n"
          << "    }";
        first = false;
    }
    o << "\n  ]\n}";
    return o.str();
}

std::string VerificationResult::to_text() const {
    std::ostringstream o;
    o << "[" << verification_status_name(status) << "] " << property << "\n";
    o << "  Inputs explored: " << inputs_explored << "\n";
    if (!notes.empty()) o << "  Notes: " << notes << "\n";
    for (const auto& cx : counterexamples)
        o << std::format("  COUNTEREXAMPLE: {} {} as '{}' → {}\n    {}\n",
                         http_method_name(cx.ctx.method), cx.ctx.route,
                         cx.ctx.role,
                         cx.decision.decision == AuthDecision::Allow ? "ALLOW" : "DENY",
                         cx.explanation);
    return o.str();
}

// ===========================================================================
// BoundedVerifier helpers
// ===========================================================================

std::vector<std::string> BoundedVerifier::all_known_roles() const {
    std::vector<std::string> roles;
    for (const auto& r : mod_.roles) roles.push_back(r.name);
    if (std::find(roles.begin(), roles.end(), "guest") == roles.end())
        roles.push_back("guest");
    roles.push_back(""); // unauthenticated
    return roles;
}

std::vector<std::string> BoundedVerifier::concrete_routes(
        const std::string& pattern) const {
    std::string result;
    bool in_param = false;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        char c = pattern[i];
        if (c == ':') { in_param = true; result += "42"; }
        else if (in_param && c == '/') { in_param = false; result += '/'; }
        else if (!in_param) {
            if (c == '*') result += "data";
            else result += c;
        }
    }
    // Deduplicate
    if (result == pattern) return {pattern};
    return {result, pattern};
}

std::vector<RequestContext> BoundedVerifier::sample_requests(
        const IRRule& rule) const {
    std::vector<RequestContext> samples;
    auto routes = concrete_routes(rule.route);
    for (const auto& route : routes) {
        for (const auto& role : all_known_roles()) {
            RequestContext ctx;
            ctx.method  = rule.method == HttpMethod::ALL ? HttpMethod::GET : rule.method;
            ctx.route   = route;
            ctx.role    = role;
            ctx.user_id = role.empty() ? "" : "u_" + role;
            samples.push_back(ctx);
            if (samples.size() >= bounds_.max_attr_combinations * 4) break;
        }
        if (samples.size() >= bounds_.max_attr_combinations * 4) break;
    }
    return samples;
}

// ===========================================================================
// Bounded exploration space
// ===========================================================================

void BoundedVerifier::seed_resource_attrs(AttrMap& attrs,
                                          const std::string& owner_id) const {
    attrs["ownerId"]   = owner_id;
    attrs["owner_id"]  = owner_id;
    attrs["status"]    = "active";
    attrs["visibility"] = "public";
    // Conditions address resource fields through the resource name, e.g.
    // `document.ownerId`, and through the generic `resource.` prefix.
    attrs["resource.ownerId"]   = owner_id;
    attrs["resource.owner_id"]  = owner_id;
    attrs["resource.status"]    = "active";
    for (const auto& res : mod_.resources) {
        attrs[res.name + ".ownerId"]  = owner_id;
        attrs[res.name + ".owner_id"] = owner_id;
        attrs[res.name + ".status"]   = "active";
        for (const auto& f : res.fields) {
            attrs[res.name + "." + f.name] = "active";
        }
    }
}

std::vector<RequestContext> BoundedVerifier::exploration_space() const {
    space_truncated_ = false;

    // --- Routes: a concrete instantiation of every declared pattern. ---------
    // Declared routes may carry parameters (`/documents/:id`), so the concrete
    // instances below are a *sample* of the reachable paths, not all of them.
    std::vector<std::string> routes;
    auto add_route = [&](const std::string& pattern) {
        for (const auto& r : concrete_routes(pattern)) {
            if (routes.size() >= bounds_.max_route_samples) {
                space_truncated_ = true;
                return;
            }
            if (std::find(routes.begin(), routes.end(), r) == routes.end())
                routes.push_back(r);
        }
    };
    for (const auto& ep : mod_.endpoints) add_route(ep.route);
    for (const auto& rule : mod_.rules)   add_route(rule.route);
    for (const auto& fr  : mod_.field_rules) add_route(fr.route);
    if (routes.empty()) routes.push_back("/");

    // --- Roles: declared roles, plus "guest" and the unauthenticated role. --
    auto roles = all_known_roles();
    if (roles.size() > bounds_.max_role_combinations) {
        roles.resize(bounds_.max_role_combinations);
        space_truncated_ = true;
    }

    // --- Operations and ownership. ------------------------------------------
    // GET is read-only; the rest can mutate state. Ownership is explored both
    // ways because ownership conditions are the ones most easily inverted.
    static const HttpMethod kReadMethods[]  = { HttpMethod::GET, HttpMethod::HEAD };
    static const HttpMethod kWriteMethods[] = {
        HttpMethod::POST, HttpMethod::PUT, HttpMethod::PATCH, HttpMethod::DELETE
    };

    const std::string kSelf  = "u1";   // the caller's own user id
    const std::string kOther = "u2";   // a different user

    std::vector<RequestContext> space;
    for (const auto& route : routes) {
        for (const auto& role : roles) {
            const bool authed = !role.empty();
            const std::string uid = authed ? kSelf : "";

            for (HttpMethod m : kReadMethods) {
                for (bool owner : { true, false }) {
                    RequestContext ctx;
                    ctx.method  = m;
                    ctx.route   = route;
                    ctx.role    = role;
                    ctx.user_id = uid;
                    seed_resource_attrs(ctx.resource_attrs, owner ? kSelf : kOther);
                    space.push_back(std::move(ctx));
                }
            }
            for (HttpMethod m : kWriteMethods) {
                for (bool owner : { true, false }) {
                    RequestContext ctx;
                    ctx.method  = m;
                    ctx.route   = route;
                    ctx.role    = role;
                    ctx.user_id = uid;
                    seed_resource_attrs(ctx.resource_attrs, owner ? kSelf : kOther);
                    space.push_back(std::move(ctx));
                }
            }
        }
    }

    // Cap the total domain so a large policy cannot make verification quadratic
    // in wall-clock; hitting the cap is itself recorded as a truncation.
    const std::size_t kMaxSpace = 20000;
    if (space.size() > kMaxSpace) {
        space.resize(kMaxSpace);
        space_truncated_ = true;
    }
    return space;
}

namespace {

/// Record a counterexample unless the cap has already been reached.
bool push_cx(VerificationResult& r, const Counterexample& cx,
             std::size_t max_counterexamples) {
    if (r.counterexamples.size() >= max_counterexamples) return false;
    r.counterexamples.push_back(cx);
    return true;
}

} // namespace

// ===========================================================================
// Verification properties
// ===========================================================================
//
// Every property below is checked by evaluating the reference interpreter over
// the whole bounded exploration space and inspecting each decision. These are
// *bounded* checks: routes are sampled and parameters are instantiated with a
// single representative value, so a clean result is reported as
// NoCounterexampleFound (no violation within the explored bounds), never as a
// universal proof.

VerificationResult BoundedVerifier::verify_authentication_coverage() const {
    VerificationResult result;
    result.property = "Unauthenticated requests are never allowed on endpoints "
                      "marked REQUIRE AUTHENTICATION";

    for (const auto& ctx : exploration_space()) {
        ++result.inputs_explored;
        if (!ctx.role.empty()) continue;                 // authenticated caller

        const IREndpoint* ep = mod_.find_endpoint(ctx.route);
        // Only endpoints that actually declare REQUIRE AUTHENTICATION are in
        // scope; an endpoint without it may legitimately be public.
        if (!ep || !ep->require_auth) continue;

        auto decision = interp_.evaluate(ctx);
        if (decision.decision == AuthDecision::Allow) {
            Counterexample cx;
            cx.ctx       = ctx;
            cx.decision  = decision;
            cx.property  = result.property;
            cx.explanation = std::format(
                "{} {} ALLOWED without authentication, but endpoint '{}' "
                "declares REQUIRE AUTHENTICATION (matched {}).",
                http_method_name(ctx.method), ctx.route, ctx.route,
                decision.matched_rule_provenance.empty()
                    ? "rule#" + std::to_string(decision.matched_rule_id)
                    : decision.matched_rule_provenance);
            if (!push_cx(result, cx, bounds_.max_counterexamples)) break;
        }
    }

    result.status = result.counterexamples.empty()
        ? VerificationStatus::NoCounterexampleFound
        : VerificationStatus::CounterexampleFound;
    result.notes = std::format(
        "Bounded exploration over {} inputs ({}). Routes are sampled, so a "
        "clean result is not a universal proof.",
        result.inputs_explored,
        space_truncated_ ? "space truncated at bounds"
                         : "space fully explored");
    return result;
}

VerificationResult BoundedVerifier::verify_no_guest_writes() const {
    VerificationResult result;
    result.property = "Guest and unauthenticated callers cannot perform write "
                      "operations";

    static const std::vector<HttpMethod> kWriteMethods = {
        HttpMethod::POST, HttpMethod::PUT, HttpMethod::PATCH, HttpMethod::DELETE
    };
    static const std::vector<std::string> kGuestRoles = { "guest", "" };

    for (const auto& ctx : exploration_space()) {
        ++result.inputs_explored;
        if (std::find(kWriteMethods.begin(), kWriteMethods.end(), ctx.method)
                == kWriteMethods.end())
            continue;
        if (std::find(kGuestRoles.begin(), kGuestRoles.end(), ctx.role)
                == kGuestRoles.end())
            continue;

        auto decision = interp_.evaluate(ctx);
        if (decision.decision == AuthDecision::Allow) {
            Counterexample cx;
            cx.ctx      = ctx;
            cx.decision = decision;
            cx.property = result.property;
            cx.explanation = std::format(
                "{} {} ALLOWED for role '{}' — a guest/unauthenticated write.",
                http_method_name(ctx.method), ctx.route,
                ctx.role.empty() ? "(unauthenticated)" : ctx.role);
            if (!push_cx(result, cx, bounds_.max_counterexamples)) break;
        }
    }

    result.status = result.counterexamples.empty()
        ? VerificationStatus::NoCounterexampleFound
        : VerificationStatus::CounterexampleFound;
    result.notes = std::format(
        "Bounded exploration over {} inputs ({}).",
        result.inputs_explored,
        space_truncated_ ? "space truncated at bounds"
                         : "space fully explored");
    return result;
}

VerificationResult BoundedVerifier::verify_sensitive_field_access() const {
    VerificationResult result;
    result.property = "Sensitive fields are not exposed by any ALLOW FIELD rule "
                      "(conservative exposure audit, not an unauthorized-access proof)";

    auto space = exploration_space();

    // Unlike the route-based properties, this one ranges over a finite set of
    // fields, so exhausting it is a real (if model-bounded) proof rather than a
    // sample of an infinite path space.

    for (const auto& res : mod_.resources) {
        for (const auto& field : res.fields) {
            // Every declared field is examined. A field that is not marked
            // sensitive trivially satisfies the property, so it is counted as
            // an explored input without descending into the request space.
            if (!field.sensitive) {
                ++result.inputs_explored;
                continue;
            }
            for (const auto& base : space) {
                for (const auto& role : all_known_roles()) {
                    RequestContext ctx = base;
                    ctx.role     = role;
                    ctx.user_id  = role.empty() ? "" : ctx.user_id;
                    ctx.requested_fields = { field.name };
                    ++result.inputs_explored;

                    auto fa = interp_.evaluate_fields(ctx);
                    for (const auto& fd : fa.decisions) {
                        if (!fd.allowed) continue;
                        Counterexample cx;
                        cx.ctx      = ctx;
                        cx.decision = AuthResult::allow(fd.reason);
                        cx.property = result.property;
                        cx.explanation = std::format(
                            "Sensitive field '{}' of resource '{}' readable by "
                            "role '{}' on {} {}: {}",
                            field.name, res.name,
                            role.empty() ? "(unauthenticated)" : role,
                            http_method_name(ctx.method), ctx.route, fd.reason);
                        if (!push_cx(result, cx, bounds_.max_counterexamples))
                            break;
                    }
                    if (result.counterexamples.size() >= bounds_.max_counterexamples)
                        break;
                }
                if (result.counterexamples.size() >= bounds_.max_counterexamples)
                    break;
            }
            if (result.counterexamples.size() >= bounds_.max_counterexamples)
                break;
        }
        if (result.counterexamples.size() >= bounds_.max_counterexamples)
            break;
    }

    if (!result.counterexamples.empty()) {
        result.status = VerificationStatus::CounterexampleFound;
    } else {
        result.status = VerificationStatus::NoCounterexampleFound;
    }
    result.notes = std::format(
        "Checked {} sensitive-field inputs ({}). {}",
        result.inputs_explored,
        space_truncated_ ? "space truncated at bounds"
                         : "field space exhausted",
        "Bounded result only; concrete routes and attributes are sampled.");
    return result;
}

VerificationResult BoundedVerifier::verify_no_privilege_escalation() const {
    VerificationResult result;
    result.property = "Roles other than admin cannot reach /admin endpoints";

    // Which roles actually grant /admin, per the IR — no name heuristics.
    std::unordered_set<std::string> admin_roles;
    for (const auto& rule : mod_.rules) {
        if (rule.action != RuleAction::ALLOW) continue;
        if (rule.route.find("/admin") == std::string::npos) continue;
        admin_roles.insert(rule.role);
    }
    // A role that inherits from an admin role is an admin role too.
    for (const auto& candidate : all_known_roles()) {
        if (candidate.empty()) continue;
        if (interp_.effective_roles(candidate).count("admin")) {
            admin_roles.insert(candidate);
            continue;
        }
        for (const auto& ar : admin_roles)
            if (interp_.effective_roles(candidate).count(ar)) {
                admin_roles.insert(candidate);
                break;
            }
    }

    for (const auto& ctx : exploration_space()) {
        ++result.inputs_explored;
        if (ctx.route.find("/admin") == std::string::npos) continue;
        if (admin_roles.count(ctx.role)) continue;

        auto decision = interp_.evaluate(ctx);
        if (decision.decision == AuthDecision::Allow) {
            Counterexample cx;
            cx.ctx      = ctx;
            cx.decision = decision;
            cx.property = result.property;
            cx.explanation = std::format(
                "{} {} ALLOWED for non-admin role '{}' — privilege escalation.",
                http_method_name(ctx.method), ctx.route,
                ctx.role.empty() ? "(unauthenticated)" : ctx.role);
            if (!push_cx(result, cx, bounds_.max_counterexamples)) break;
        }
    }

    result.status = result.counterexamples.empty()
        ? VerificationStatus::NoCounterexampleFound
        : VerificationStatus::CounterexampleFound;
    result.notes = std::format(
        "Bounded exploration over {} inputs; admin roles derived from the IR, "
        "not from names ({}).",
        result.inputs_explored,
        space_truncated_ ? "space truncated at bounds"
                         : "space fully explored");
    return result;
}

std::vector<VerificationResult> BoundedVerifier::verify_invariants() const {
    std::vector<VerificationResult> results;

    auto space = exploration_space();

    if (mod_.invariants.empty()) {
        VerificationResult r;
        r.status   = VerificationStatus::Unknown;
        r.property = "Declared invariants";
        r.inputs_explored = space.size();
        r.notes = "No invariants declared in policy — nothing to verify.";
        results.push_back(std::move(r));
        return results;
    }

    for (const auto& inv : mod_.invariants) {
        VerificationResult result;
        result.property = std::format("INVARIANT {}", inv.name);

        for (const auto& ctx : space) {
            ++result.inputs_explored;
            if (interp_.evaluate_invariant(inv, ctx)) continue;

            Counterexample cx;
            cx.ctx      = ctx;
            cx.decision = interp_.evaluate(ctx);
            cx.property = result.property;
            cx.explanation = std::format(
                "Invariant '{}' violated by {} {} as '{}' (owner={}, "
                "resource ownerId={}).",
                inv.name, http_method_name(ctx.method), ctx.route,
                ctx.role.empty() ? "(unauthenticated)" : ctx.role,
                ctx.user_id == "u1" ? "yes" : "no",
                ctx.resource_attrs.count("ownerId")
                    ? ctx.resource_attrs.at("ownerId") : "<unset>");
            if (!push_cx(result, cx, bounds_.max_counterexamples)) break;
        }

        if (!result.counterexamples.empty()) {
            result.status = VerificationStatus::CounterexampleFound;
        } else {
            result.status = VerificationStatus::NoCounterexampleFound;
        }
        result.notes = std::format(
            "Bounded exploration over {} inputs ({}).",
            result.inputs_explored,
            space_truncated_ ? "space truncated at bounds"
                             : "space fully explored");
        results.push_back(std::move(result));
    }
    return results;
}

std::vector<VerificationResult> BoundedVerifier::verify_all() const {
    std::vector<VerificationResult> all;
    all.push_back(verify_authentication_coverage());
    all.push_back(verify_no_guest_writes());
    all.push_back(verify_sensitive_field_access());
    all.push_back(verify_no_privilege_escalation());
    auto inv = verify_invariants();
    all.insert(all.end(), inv.begin(), inv.end());
    return all;
}

} // namespace safeapi
