// safeapi/js_codegen.cpp – JavaScript code generator (from typed IR).
// C++20 | SafeAPI compiler – Milestone 6

#include "js_codegen.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace safeapi {
namespace fs = std::filesystem;

// ===========================================================================
// String escaping helpers
// ===========================================================================

std::string JSCodeGenerator::js_string(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (char c : s) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n";  break;
        case '\r': out += "\\r";  break;
        case '\t': out += "\\t";  break;
        default:   out += c;      break;
        }
    }
    return "\"" + out + "\"";
}

// Convert a SafeAPI route pattern to a JS regex string.
// /users/:id  →  ^\/users\/([^\/]+)$
// /api/*      →  ^\/api\/.*$
std::string JSCodeGenerator::js_regex(const std::string& pattern) {
    std::string out = "^";
    bool wildcard_end = false;
    for (std::size_t i = 0; i < pattern.size(); ++i) {
        char c = pattern[i];
        if (c == '/') {
            out += "\\/";
        } else if (c == ':') {
            // param: consume until '/' or end
            std::string param_name;
            ++i;
            while (i < pattern.size() && pattern[i] != '/') param_name += pattern[i++];
            --i;
            out += "([^\\/]+)";
        } else if (c == '*') {
            out += ".*";
            wildcard_end = true;
        } else if (c == '.' || c == '+' || c == '?' || c == '(' ||
                   c == ')' || c == '[' || c == ']' || c == '{' ||
                   c == '}' || c == '^' || c == '$' || c == '|') {
            out += '\\';
            out += c;
        } else {
            out += c;
        }
    }
    if (!wildcard_end) out += "$";
    return out;
}

// Convert an IRCondition tree to a JS expression string.
std::string JSCodeGenerator::condition_to_js(const IRCondition& cond, int depth) {
    switch (cond.kind) {
    case IRCondition::Kind::Literal:
        if (cond.value.raw == "true")  return "true";
        if (cond.value.raw == "false") return "false";
        return js_string(cond.value.raw);

    case IRCondition::Kind::Attribute: {
        // Map dotted attribute paths to JS context access
        const auto& a = cond.attribute;
        if (a == "request.authenticated" || a == "authenticated")
            return "ctx.authenticated";
        if (a == "request.user.id" || a == "user.id")
            return "ctx.userId";
        if (a == "request.user.role" || a == "user.role")
            return "ctx.role";
        if (a == "request.method")
            return "ctx.method";
        if (a == "request.path" || a == "request.route")
            return "ctx.path";
        // resource attributes
        if (a.starts_with("resource."))
            return "ctx.resource[" + js_string(a.substr(9)) + "]";
        // params (e.g. params.id)
        if (a.starts_with("params."))
            return "ctx.params[" + js_string(a.substr(7)) + "]";
        return "ctx.attrs[" + js_string(a) + "]";
    }

    case IRCondition::Kind::FunctionCall:
        if (cond.attribute == "hasRole") {
            std::string arg = cond.children.empty() ? "\"\"" :
                condition_to_js(*cond.children[0], depth + 1);
            return "safeapi_hasRole(ctx, " + arg + ")";
        }
        return "false";

    case IRCondition::Kind::UnaryNot:
        if (cond.children.empty()) return "true";
        return "!(" + condition_to_js(*cond.children[0], depth + 1) + ")";

    case IRCondition::Kind::BinaryAnd:
        if (cond.children.size() < 2) return "true";
        return "(" + condition_to_js(*cond.children[0], depth + 1) +
               " && " + condition_to_js(*cond.children[1], depth + 1) + ")";

    case IRCondition::Kind::BinaryOr:
        if (cond.children.size() < 2) return "false";
        return "(" + condition_to_js(*cond.children[0], depth + 1) +
               " || " + condition_to_js(*cond.children[1], depth + 1) + ")";

    case IRCondition::Kind::Comparison: {
        if (cond.children.size() < 2) return "false";
        std::string l = condition_to_js(*cond.children[0], depth + 1);
        std::string r = condition_to_js(*cond.children[1], depth + 1);
        const auto& op = cond.op;
        if (op == "==" || op == "EQ" || op == "!=" || op == "NEQ" || op == "<" || op == "<=" || op == ">" || op == ">=")
            return "safeapi_compare(" + l + ", " + r + ", " + js_string(op) + ")";
        return "false";
    }
    }
    return "false";
}

// ===========================================================================
// Simple SHA-256 approximation (deterministic, for integrity only — not crypto)
// We use a FNV-1a based 64-bit hash encoded as hex for artifact hashing.
// Production code should use a proper SHA-256 implementation.
// ===========================================================================

std::string JSCodeGenerator::sha256_hex(const std::string& data) const {
    // FNV-1a 64-bit
    uint64_t hash = 14695981039346656037ULL;
    for (unsigned char c : data) {
        hash ^= static_cast<uint64_t>(c);
        hash *= 1099511628211ULL;
    }
    // Expand to 64 hex chars for appearance of SHA-256 (not cryptographic)
    std::ostringstream oss;
    oss << std::hex << std::setfill('0')
        << std::setw(16) << hash
        << std::setw(16) << (hash ^ 0xdeadbeefcafeULL)
        << std::setw(16) << (hash * 6364136223846793005ULL)
        << std::setw(16) << (hash ^ 0xabcdef012345678ULL);
    return oss.str();
}

// ===========================================================================
// JS file emission helpers
// ===========================================================================

std::string JSCodeGenerator::emit_header(const IRModule& mod,
                                          const BuildConfig& cfg) const {
    std::ostringstream o;
    if (opts_.strict_mode)
        o << "\"use strict\";\n\n";
    o << "// ============================================================\n";
    o << "// SafeAPI Generated Policy Middleware\n";
    o << "// Policy version is recorded in the IR artifact.\n";
    o << "// Compiler: SafeAPI " << cfg.compiler_version << "\n";
    o << "// Generated: " << cfg.timestamp << "\n";
    o << "// DO NOT EDIT — regenerate using the safeapi compiler\n";
    o << "// ============================================================\n\n";
    return o.str();
}

std::string JSCodeGenerator::emit_role_hierarchy(const IRModule& mod,
                                                   std::vector<SourceMapEntry>& sm,
                                                   int& line) const {
    std::ostringstream o;
    o << "// ── Role hierarchy ──────────────────────────────────────────\n";
    o << "const SAFEAPI_ROLE_HIERARCHY = {\n";
    for (const auto& role : mod.roles) {
        o << "  " << js_string(role.name) << ": [";
        bool first = true;
        for (const auto& p : role.extends_list) {
            if (!first) o << ", ";
            o << js_string(p);
            first = false;
        }
        o << "],\n";
    }
    o << "};\n\n";

    o << "function safeapi_effectiveRoles(role) {\n";
    o << "  const seen = new Set();\n";
    o << "  const queue = [role];\n";
    o << "  while (queue.length > 0) {\n";
    o << "    const cur = queue.pop();\n";
    o << "    if (seen.has(cur)) continue;\n";
    o << "    seen.add(cur);\n";
    o << "    const parents = SAFEAPI_ROLE_HIERARCHY[cur] || [];\n";
    o << "    for (const p of parents) if (!seen.has(p)) queue.push(p);\n";
    o << "  }\n";
    o << "  return seen;\n";
    o << "}\n\n";

    o << "function safeapi_hasRole(ctx, requiredRole) {\n";
    o << "  if (!ctx || !ctx.role) return false;\n";
    o << "  return safeapi_effectiveRoles(ctx.role).has(requiredRole);\n";
    o << "}\n\n";
    return o.str();
}

std::string JSCodeGenerator::emit_route_matcher(const IRModule& mod) const {
    std::ostringstream o;
    o << R"JS(
function safeapi_compare(left, right, op) {
  const scalar = value => value !== null && ['string', 'number', 'boolean'].includes(typeof value);
  if (!scalar(left) || !scalar(right)) return false;
  const l = String(left), r = String(right);
  if (op === '==' || op === 'EQ') return l === r;
  if (op === '!=' || op === 'NEQ') return l !== r;
  const decimal = /^[+-]?(?:[0-9]+(?:\.[0-9]*)?|\.[0-9]+)(?:[eE][+-]?[0-9]+)?$/;
  if (!decimal.test(l) || !decimal.test(r)) return false;
  const a = Number(l), b = Number(r);
  if (!Number.isFinite(a) || !Number.isFinite(b)) return false;
  if (op === '<') return a < b;
  if (op === '<=') return a <= b;
  if (op === '>') return a > b;
  if (op === '>=') return a >= b;
  return false;
}
)JS";
    o << "// ── Route matcher ───────────────────────────────────────────\n";
    o << "function safeapi_matchRoute(pattern, path) {\n";
    o << "  const patterns = {\n";
    // Deduplicate routes seen in rules + endpoints
    std::vector<std::string> routes;
    for (const auto& r : mod.rules)
        if (std::find(routes.begin(), routes.end(), r.route) == routes.end())
            routes.push_back(r.route);
    for (const auto& ep : mod.endpoints)
        if (std::find(routes.begin(), routes.end(), ep.route) == routes.end())
            routes.push_back(ep.route);

    for (const auto& route : routes) {
        o << "    " << js_string(route) << ": /" << js_regex(route) << "/,\n";
    }
    o << "  };\n";
    o << "  const re = patterns[pattern];\n";
    o << "  if (!re) return false;\n";
    o << "  return re.test(path);\n";
    o << "}\n\n";

    o << "function safeapi_extractParams(pattern, path) {\n";
    o << "  const pParts = pattern.split('/');\n";
    o << "  const cParts = path.split('/');\n";
    o << "  const params = {};\n";
    o << "  for (let i = 0; i < pParts.length && i < cParts.length; i++) {\n";
    o << "    if (pParts[i].startsWith(':')) params[pParts[i].slice(1)] = cParts[i];\n";
    o << "  }\n";
    o << "  return params;\n";
    o << "}\n\n";
    return o.str();
}

std::string JSCodeGenerator::emit_rule_table(const IRModule& mod,
                                              std::vector<SourceMapEntry>& sm,
                                              int& line) const {
    std::ostringstream o;
    o << "// ── Access control rules ────────────────────────────────────\n";
    o << "const SAFEAPI_RULES = [\n";
    for (const auto& rule : mod.rules) {
        std::string cond_js = "null";
        if (rule.condition.has_value() && *rule.condition)
            cond_js = "(ctx) => " + condition_to_js(**rule.condition);

        o << "  { // rule #" << rule.id << " — "
          << http_method_name(rule.method) << " " << rule.route
          << " for " << rule.role << "\n";
        o << "    id: " << rule.id << ",\n";
        o << "    action: " << js_string(rule.action == RuleAction::ALLOW ? "ALLOW" : "DENY") << ",\n";
        o << "    method: " << js_string(std::string(http_method_name(rule.method))) << ",\n";
        o << "    route: " << js_string(rule.route) << ",\n";
        o << "    role: " << js_string(rule.role) << ",\n";
        o << "    requireAuth: " << (rule.require_auth ? "true" : "false") << ",\n";
        o << "    condition: " << cond_js << ",\n";
        o << "    src: { line: " << rule.span.start.line
                               << ", col: " << rule.span.start.column << " },\n";
        o << "  },\n";

        // Source map entry
        SourceMapEntry sme;
        sme.generated_line  = line;
        sme.rule_provenance = "rule#" + std::to_string(rule.id);
        sme.original_span   = rule.span;
        sme.description     = std::format("{} {} for {}",
            http_method_name(rule.method), rule.route, rule.role);
        sm.push_back(sme);
        line += 9;
    }
    o << "];\n\n";
    return o.str();
}

std::string JSCodeGenerator::emit_field_rule_table(const IRModule& mod,
                                                    std::vector<SourceMapEntry>& sm,
                                                    int& line) const {
    std::ostringstream o;
    o << "// ── Field permission rules ──────────────────────────────────\n";
    o << "const SAFEAPI_FIELD_RULES = [\n";
    for (const auto& fr : mod.field_rules) {
        o << "  { id: " << fr.id
          << ", action: " << js_string(fr.action == RuleAction::ALLOW ? "ALLOW" : "DENY")
          << ", route: " << js_string(fr.route)
          << ", role: " << js_string(fr.role)
          << ", fields: [";
        bool first = true;
        for (const auto& fref : fr.fields) {
            if (!first) o << ", ";
            std::string fname = fref.resource.empty() ? fref.field
                                                       : fref.resource + "." + fref.field;
            o << js_string(fname);
            first = false;
        }
        o << "] },\n";
        line++;
    }
    o << "];\n\n";
    return o.str();
}

std::string JSCodeGenerator::emit_auth_function(const IRModule& mod) const {
    std::ostringstream o;
    o << "// ── Core authorization function ─────────────────────────────\n";
    o << "function safeapi_authorize(ctx) {\n";
    o << "  // Fail closed: missing context = deny\n";
    o << "  if (!ctx || !ctx.method || !ctx.path) {\n";
    o << "    return { allowed: false, reason: 'Missing request context', ruleId: 0 };\n";
    o << "  }\n\n";
    o << "  // Check endpoint authentication requirements\n";
    o << "  const endpointAuth = SAFEAPI_ENDPOINTS[ctx.path] || null;\n";
    o << "  if (endpointAuth && endpointAuth.requireAuth && !ctx.authenticated) {\n";
    o << "    return { allowed: false, reason: 'Authentication required', ruleId: 0 };\n";
    o << "  }\n\n";
    o << "  // Also check by route pattern\n";
    o << "  for (const [route, ep] of Object.entries(SAFEAPI_ENDPOINTS)) {\n";
    o << "    if (safeapi_matchRoute(route, ctx.path) && ep.requireAuth && !ctx.authenticated) {\n";
    o << "      return { allowed: false, reason: `Authentication required for ${route}`, ruleId: 0 };\n";
    o << "    }\n";
    o << "  }\n\n";
    o << "  const effectiveRoles = ctx.role ? safeapi_effectiveRoles(ctx.role) : new Set();\n\n";
    o << "  // Evaluate rules (DENY rules first — deny-overrides semantics)\n";
    o << "  for (const rule of SAFEAPI_RULES) {\n";
    o << "    if (rule.action !== 'DENY') continue;\n";
    o << "    if (rule.method !== '*' && rule.method !== ctx.method) continue;\n";
    o << "    if (!safeapi_matchRoute(rule.route, ctx.path)) continue;\n";
    o << "    if (!effectiveRoles.has(rule.role) && ctx.role !== rule.role) continue;\n";
    o << "    if (rule.requireAuth && !ctx.authenticated) continue;\n";
    o << "    const params = safeapi_extractParams(rule.route, ctx.path);\n";
    o << "    const ctxWithParams = { ...ctx, params };\n";
    o << "    if (rule.condition !== null && !rule.condition(ctxWithParams)) continue;\n";
    o << "    return { allowed: false, reason: `DENY rule #${rule.id}`, ruleId: rule.id, src: rule.src };\n";
    o << "  }\n\n";
    o << "  // Evaluate ALLOW rules\n";
    o << "  for (const rule of SAFEAPI_RULES) {\n";
    o << "    if (rule.action !== 'ALLOW') continue;\n";
    o << "    if (rule.method !== '*' && rule.method !== ctx.method) continue;\n";
    o << "    if (!safeapi_matchRoute(rule.route, ctx.path)) continue;\n";
    o << "    if (!effectiveRoles.has(rule.role) && ctx.role !== rule.role) continue;\n";
    o << "    if (rule.requireAuth && !ctx.authenticated) continue;\n";
    o << "    const params = safeapi_extractParams(rule.route, ctx.path);\n";
    o << "    const ctxWithParams = { ...ctx, params };\n";
    o << "    if (rule.condition !== null && !rule.condition(ctxWithParams)) continue;\n";
    o << "    return { allowed: true, reason: `ALLOW rule #${rule.id}`, ruleId: rule.id, src: rule.src };\n";
    o << "  }\n\n";
    o << "  // Default deny\n";
    o << "  return { allowed: false, reason: 'No matching ALLOW rule (default-deny)', ruleId: 0 };\n";
    o << "}\n\n";
    return o.str();
}

std::string JSCodeGenerator::emit_field_auth_function(const IRModule& mod) const {
    std::ostringstream o;
    o << "// ── Field-level authorization ────────────────────────────────\n";
    o << "function safeapi_authorizeFields(ctx, requestedFields) {\n";
    o << "  if (!Array.isArray(requestedFields)) return [];\n";
    o << "  const effectiveRoles = ctx.role ? safeapi_effectiveRoles(ctx.role) : new Set();\n";
    o << "  return requestedFields.map(field => {\n";
    o << "    // Check DENY FIELD rules first\n";
    o << "    for (const fr of SAFEAPI_FIELD_RULES) {\n";
    o << "      if (fr.action !== 'DENY') continue;\n";
    o << "      if (!effectiveRoles.has(fr.role) && ctx.role !== fr.role) continue;\n";
    o << "      if (!safeapi_matchRoute(fr.route, ctx.path)) continue;\n";
    o << "      if (fr.fields.includes(field) || fr.fields.some(f => f.endsWith('.'+field))) {\n";
    o << "        return { field, allowed: false, reason: `DENY FIELD rule #${fr.id}` };\n";
    o << "      }\n";
    o << "    }\n";
    o << "    // Check ALLOW FIELD rules\n";
    o << "    for (const fr of SAFEAPI_FIELD_RULES) {\n";
    o << "      if (fr.action !== 'ALLOW') continue;\n";
    o << "      if (!effectiveRoles.has(fr.role) && ctx.role !== fr.role) continue;\n";
    o << "      if (!safeapi_matchRoute(fr.route, ctx.path)) continue;\n";
    o << "      if (fr.fields.includes(field) || fr.fields.some(f => f.endsWith('.'+field))) {\n";
    o << "        return { field, allowed: true, reason: `ALLOW FIELD rule #${fr.id}` };\n";
    o << "      }\n";
    o << "    }\n";
    o << "    return { field, allowed: false, reason: 'No ALLOW FIELD rule found (default-deny)' };\n";
    o << "  });\n";
    o << "}\n\n";
    return o.str();
}

std::string JSCodeGenerator::emit_invariant_checker(const IRModule& mod) const {
    std::ostringstream o;
    o << "// ── Invariant checks ────────────────────────────────────────\n";
    o << "function safeapi_checkInvariants(ctx) {\n";
    o << "  const violated = [];\n";
    for (const auto& inv : mod.invariants) {
        if (!inv.condition) continue;
        std::string cond_js = condition_to_js(*inv.condition);
        o << "  if (!(" << cond_js << ")) violated.push(" << js_string(inv.name) << ");\n";
    }
    o << "  return violated;\n";
    o << "}\n\n";
    return o.str();
}

std::string JSCodeGenerator::emit_middleware(const IRModule& mod) const {
    std::ostringstream o;
    o << "// ── Express middleware factory ───────────────────────────────\n";
    o << "function createSafeAPIMiddleware(options = {}) {\n";
    o << "  const {\n";
    o << "    getIdentity,      // fn(req) -> { role, userId, authenticated }\n";
    o << "    getResource,      // fn(req) -> object|null (from trusted data store)\n";
    o << "    onDenied,         // fn(req, res, reason)\n";
    o << "    onAudit,          // fn(event) — optional audit log sink\n";
    o << "    failOnMissingIdentity = true,\n";
    o << "  } = options;\n\n";
    o << "  if (typeof getIdentity !== 'function')\n";
    o << "    throw new Error('SafeAPI: getIdentity must be a function');\n\n";
    o << "  return async function safeapiMiddleware(req, res, next) {\n";
    o << "    let identity;\n";
    o << "    try {\n";
    o << "      identity = await getIdentity(req);\n";
    o << "    } catch (err) {\n";
    o << "      if (failOnMissingIdentity) {\n";
    o << "        res.status(401).json({ error: 'Authentication required' });\n";
    o << "        return;\n";
    o << "      }\n";
    o << "      identity = { role: null, userId: null, authenticated: false };\n";
    o << "    }\n\n";
    o << "    // NEVER trust client-supplied roles — always use getIdentity result\n";
    o << "    let resource = null;\n";
    o << "    try {\n";
    o << "      if (typeof getResource === 'function') resource = await getResource(req);\n";
    o << "    } catch (err) {\n";
    o << "      res.status(403).json({ error: 'Resource context unavailable' });\n";
    o << "      return;\n";
    o << "    }\n";
    o << "    if (identity && (identity.authenticated !== true || typeof identity.userId !== 'string' || !identity.userId || typeof identity.role !== 'string' || !identity.role)) {\n";
    o << "      res.status(401).json({ error: 'Invalid authentication context' });\n";
    o << "      return;\n";
    o << "    }\n\n";
    o << "    const ctx = {\n";
    o << "      method: req.method,\n";
    o << "      path: req.path,\n";
    o << "      role: identity && identity.role ? String(identity.role) : '',\n";
    o << "      userId: identity && identity.userId ? String(identity.userId) : '',\n";
    o << "      authenticated: !!(identity && identity.authenticated),\n";
    o << "      resource: resource || {},\n";
    o << "      params: req.params || {},\n";
    o << "      attrs: {},\n";
    o << "    };\n\n";
    o << "    const decision = safeapi_authorize(ctx);\n\n";
    o << "    if (typeof onAudit === 'function') {\n";
    o << "      onAudit({\n";
    o << "        timestamp: new Date().toISOString(),\n";
    o << "        method: ctx.method, path: ctx.path,\n";
    o << "        role: ctx.role, userId: ctx.userId,\n";
    o << "        allowed: decision.allowed,\n";
    o << "        reason: decision.reason,\n";
    o << "        ruleId: decision.ruleId,\n";
    o << "        src: decision.src || null,\n";
    o << "      });\n";
    o << "    }\n\n";
    o << "    if (!decision.allowed) {\n";
    o << "      if (typeof onDenied === 'function') {\n";
    o << "        onDenied(req, res, decision.reason);\n";
    o << "      } else {\n";
    o << "        res.status(403).json({ error: 'Forbidden', reason: decision.reason });\n";
    o << "      }\n";
    o << "      return;\n";
    o << "    }\n\n";
    o << "    // Attach authorization context to req for downstream use\n";
    o << "    req.safeapi = { ctx, decision, authorize: safeapi_authorize,\n";
    o << "                    authorizeFields: safeapi_authorizeFields };\n";
    o << "    next();\n";
    o << "  };\n";
    o << "}\n\n";
    return o.str();
}

std::string JSCodeGenerator::emit_exports() const {
    std::ostringstream o;
    o << "// ── Exports ──────────────────────────────────────────────────\n";
    o << "module.exports = {\n";
    o << "  createSafeAPIMiddleware,\n";
    o << "  safeapi_authorize,\n";
    o << "  safeapi_authorizeFields,\n";
    o << "  safeapi_effectiveRoles,\n";
    o << "  safeapi_checkInvariants,\n";
    o << "  SAFEAPI_RULES,\n";
    o << "  SAFEAPI_FIELD_RULES,\n";
    o << "  SAFEAPI_ENDPOINTS,\n";
    o << "  SAFEAPI_ROLE_PARENTS: SAFEAPI_ROLE_HIERARCHY,\n";
    o << "};\n";
    return o.str();
}

std::string JSCodeGenerator::emit_validator() const {
    std::ostringstream o;
    o << "// ── Artifact self-validator ──────────────────────────────────\n";
    o << "function safeapi_validate() {\n";
    o << "  if (typeof SAFEAPI_RULES === 'undefined') throw new Error('SAFEAPI_RULES missing');\n";
    o << "  if (!Array.isArray(SAFEAPI_RULES)) throw new Error('SAFEAPI_RULES must be array');\n";
    o << "  if (typeof safeapi_authorize !== 'function') throw new Error('safeapi_authorize missing');\n";
    o << "  return true;\n";
    o << "}\n";
    o << "safeapi_validate(); // Run at load time — throw prevents activation\n\n";
    return o.str();
}

// ===========================================================================
// Endpoint table emission
// ===========================================================================

static std::string js_str_local(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    for (char c : s) {
        switch (c) {
        case '"':  out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n";  break;
        case '\r': out += "\\r";  break;
        case '\t': out += "\\t";  break;
        default:   out += c;      break;
        }
    }
    return "\"" + out + "\"";
}

static std::string emit_endpoint_table(const IRModule& mod) {
    std::ostringstream o;
    o << "// ── Endpoint metadata ───────────────────────────────────────\n";
    o << "const SAFEAPI_ENDPOINTS = {\n";
    for (const auto& ep : mod.endpoints) {
        o << "  " << js_str_local(ep.route) << ": {"
          << " requireAuth: " << (ep.require_auth ? "true" : "false")
          << ", hasRateLimit: " << (ep.has_rate_limit ? "true" : "false");
        if (!ep.description.empty())
            o << ", desc: " << js_str_local(ep.description);
        o << " },\n";
    }
    o << "};\n\n";
    return o.str();
}

// ===========================================================================
// Main generate() function
// ===========================================================================

GeneratedArtifacts JSCodeGenerator::generate(
        const IRModule&              mod,
        const PolicyGraph&           graph,
        const std::vector<Finding>&  findings,
        const DiagnosticEngine&      diag,
        const BuildConfig&           build_cfg,
        const std::string&           source_path) const {

    GeneratedArtifacts arts;
    std::vector<SourceMapEntry> sm;
    int line = 1;

    // ── Build JS middleware ────────────────────────────────────────────────
    std::ostringstream js;
    js << emit_header(mod, build_cfg);
    line += 10;
    js << emit_role_hierarchy(mod, sm, line);
    line += 15;
    js << emit_route_matcher(mod);
    line += 10;
    js << emit_endpoint_table(mod);
    line += static_cast<int>(mod.endpoints.size() + 3);
    js << emit_rule_table(mod, sm, line);
    line += static_cast<int>(mod.rules.size() * 10 + 3);
    js << emit_field_rule_table(mod, sm, line);
    js << emit_auth_function(mod);
    js << emit_field_auth_function(mod);
    if (opts_.include_invariant_checks)
        js << emit_invariant_checker(mod);
    js << emit_middleware(mod);
    js << emit_validator();
    js << emit_exports();

    arts.js_middleware    = js.str();
    arts.ir_json          = mod.to_json();
    arts.graph_json       = graph.to_json();
    arts.source_map       = std::move(sm);
    arts.source_map_json  = build_source_map(arts.source_map);

    // ── Security analysis JSON ─────────────────────────────────────────────
    {
        std::ostringstream a;
        a << "{\n  \"findings\": [\n";
        bool first = true;
        for (const auto& f : findings) {
            if (!first) a << ",\n";
            a << "    " << f.to_json();
            first = false;
        }
        a << "\n  ]\n}";
        arts.analysis_json = a.str();
    }

    // ── Diagnostics JSON ───────────────────────────────────────────────────
    arts.diagnostics_json = diag.to_json();

    // ── Manifest (computed after all artifacts ready) ──────────────────────
    arts.manifest_json = build_manifest(arts, build_cfg, source_path);

    arts.ok = true;
    return arts;
}

// ===========================================================================
// Source map
// ===========================================================================

std::string JSCodeGenerator::build_source_map(
        const std::vector<SourceMapEntry>& sm) const {
    std::ostringstream o;
    o << "{\n  \"version\": 3,\n  \"mappings\": [\n";
    bool first = true;
    for (const auto& e : sm) {
        if (!first) o << ",\n";
        o << "    {\"generated_line\": " << e.generated_line
          << ", \"rule\": \"" << e.rule_provenance << "\""
          << ", \"source_line\": " << e.original_span.start.line
          << ", \"source_col\": "  << e.original_span.start.column
          << ", \"desc\": \"" << e.description << "\"}";        first = false;
    }
    o << "\n  ]\n}";
    return o.str();
}

// ===========================================================================
// Manifest
// ===========================================================================

std::string JSCodeGenerator::build_manifest(const GeneratedArtifacts& arts,
                                             const BuildConfig& cfg,
                                             const std::string& source_path) const {
    std::ostringstream o;
    o << "{\n";
    o << "  \"compiler_version\": " << js_string(cfg.compiler_version) << ",\n";
    o << "  \"language_version\": \"1.0\",\n";
    o << "  \"target\": " << js_string(cfg.target) << ",\n";
    o << "  \"optimized\": " << (cfg.optimized ? "true" : "false") << ",\n";
    o << "  \"debug_info\": " << (cfg.debug_info ? "true" : "false") << ",\n";
    o << "  \"timestamp\": " << js_string(cfg.timestamp) << ",\n";
    o << "  \"source\": " << js_string(source_path) << ",\n";
    o << "  \"artifact_hashes\": {\n";
    o << "    \"policy.generated.js\": " << js_string(sha256_hex(arts.js_middleware)) << ",\n";
    o << "    \"policy.ir.json\": "      << js_string(sha256_hex(arts.ir_json)) << ",\n";
    o << "    \"policy.graph.json\": "   << js_string(sha256_hex(arts.graph_json)) << ",\n";
    o << "    \"policy.analysis.json\": "<< js_string(sha256_hex(arts.analysis_json)) << ",\n";
    o << "    \"policy.source-map.json\":" << js_string(sha256_hex(arts.source_map_json)) << "\n";
    o << "  },\n";
    o << "  \"integrity_note\": \"Hashes are FNV-1a-based integrity checks, not cryptographic signatures.\"\n";
    o << "}";
    return o.str();
}

// ===========================================================================
// Atomic artifact write
// ===========================================================================

bool JSCodeGenerator::write_artifacts(const GeneratedArtifacts& arts,
                                       const fs::path& output_dir) const {
    if (!arts.ok) return false;

    // Write to a staging directory first, then rename atomically
    fs::path staging = output_dir / ".safeapi_staging";

    std::error_code ec;
    fs::create_directories(staging, ec);
    if (ec) return false;

    auto write = [&](const std::string& name, const std::string& content) -> bool {
        std::ofstream f(staging / name, std::ios::binary);
        if (!f) return false;
        f << content;
        return f.good();
    };

    // Write all artifacts to staging
    if (!write("policy.generated.js",     arts.js_middleware))    return false;
    if (!write("policy.ir.json",          arts.ir_json))          return false;
    if (!write("policy.graph.json",       arts.graph_json))       return false;
    if (!write("policy.analysis.json",    arts.analysis_json))    return false;
    if (!write("policy.diagnostics.json", arts.diagnostics_json)) return false;
    if (!write("policy.manifest.json",    arts.manifest_json))    return false;
    if (!write("policy.source-map.json",  arts.source_map_json))  return false;

    // Move staging files to output_dir atomically (per-file rename)
    fs::create_directories(output_dir, ec);
    if (ec) return false;

    static const std::vector<std::string> kArtifacts = {
        "policy.generated.js", "policy.ir.json", "policy.graph.json",
        "policy.analysis.json", "policy.diagnostics.json",
        "policy.manifest.json", "policy.source-map.json",
    };

    for (const auto& name : kArtifacts) {
        fs::rename(staging / name, output_dir / name, ec);
        if (ec) {
            // Copy as fallback (cross-device rename)
            fs::copy_file(staging / name, output_dir / name,
                          fs::copy_options::overwrite_existing, ec);
            if (ec) return false;
        }
    }

    fs::remove(staging, ec); // best-effort cleanup
    return true;
}

} // namespace safeapi
