// safeapi/typed_ir.cpp – IR implementation: lowering, serialisation, verification.
// C++20 | SafeAPI compiler – Milestone 5

#include "typed_ir.hpp"

#include <algorithm>
#include <format>
#include <sstream>
#include <unordered_set>

namespace safeapi {

static std::string json_string(const std::string& input) {
    std::string out = "\"";
    const char* hex = "0123456789abcdef";
    for (unsigned char c : input) {
        if (c == '"' || c == '\\') { out += '\\'; out += static_cast<char>(c); }
        else if (c < 32) { out += "\\u00"; out += hex[c >> 4]; out += hex[c & 15]; }
        else out += static_cast<char>(c);
    }
    return out + "\"";
}

// ===========================================================================
// IRType helpers
// ===========================================================================

std::string_view ir_type_name(IRType t) {
    switch (t) {
        case IRType::String:  return "string";
        case IRType::Number:  return "number";
        case IRType::Boolean: return "boolean";
        case IRType::Date:    return "date";
        case IRType::Array:   return "array";
        case IRType::Object:  return "object";
        default:              return "unknown";
    }
}

IRType ir_type_from_string(const std::string& s) {
    if (s == "string"  || s == "String")  return IRType::String;
    if (s == "number"  || s == "Number")  return IRType::Number;
    if (s == "boolean" || s == "Boolean") return IRType::Boolean;
    if (s == "date"    || s == "Date")    return IRType::Date;
    if (s == "array"   || s == "Array")   return IRType::Array;
    if (s == "object"  || s == "Object")  return IRType::Object;
    return IRType::Unknown;
}

// ===========================================================================
// IRValue
// ===========================================================================

IRValue IRValue::from_literal(const LiteralExpr& lit) {
    IRValue v;
    v.raw = lit.value;
    switch (lit.kind) {
        case LiteralExpr::Kind::String:  v.type = IRType::String;  break;
        case LiteralExpr::Kind::Number:  v.type = IRType::Number;  break;
        case LiteralExpr::Kind::Boolean: v.type = IRType::Boolean; break;
        case LiteralExpr::Kind::Null:    v.type = IRType::Unknown; break;
    }
    return v;
}

std::string IRValue::to_json() const {
    if (type == IRType::String)  return json_string(raw);
    if (type == IRType::Boolean) return raw; // true / false
    if (type == IRType::Number)  return raw;
    return json_string(raw); // Unknown → string
}

// ===========================================================================
// IRCondition
// ===========================================================================

static std::string indent_str(int n) {
    return std::string(static_cast<std::size_t>(n) * 2, ' ');
}

std::string IRCondition::to_json(int indent) const {
    std::ostringstream o;
    const std::string  I = indent_str(indent);
    const std::string  I2 = indent_str(indent + 1);
    o << "{\n";
    o << I2 << "\"kind\": \"";
    switch (kind) {
        case Kind::Literal:      o << "Literal";      break;
        case Kind::Attribute:    o << "Attribute";    break;
        case Kind::FunctionCall: o << "FunctionCall"; break;
        case Kind::UnaryNot:     o << "UnaryNot";     break;
        case Kind::BinaryAnd:    o << "BinaryAnd";    break;
        case Kind::BinaryOr:     o << "BinaryOr";     break;
        case Kind::Comparison:   o << "Comparison";   break;
    }
    o << "\"";
    if (!op.empty())        o << ",\n" << I2 << "\"op\": \"" << op << "\"";
    if (!attribute.empty()) o << ",\n" << I2 << "\"attribute\": \"" << attribute << "\"";
    if (kind == Kind::Literal)
        o << ",\n" << I2 << "\"value\": " << value.to_json();
    if (!children.empty()) {
        o << ",\n" << I2 << "\"children\": [\n";
        for (std::size_t i = 0; i < children.size(); ++i) {
            o << I2 << "  " << children[i]->to_json(indent + 2);
            if (i + 1 < children.size()) o << ",";
            o << "\n";
        }
        o << I2 << "]";
    }
    o << "\n" << I << "}";
    return o.str();
}

// Lower an expression tree to an IRCondition
std::shared_ptr<IRCondition> IRCondition::lower(const Expr* expr) {
    if (!expr) return nullptr;
    auto node = std::make_shared<IRCondition>();
    node->span = expr->span;

    if (const auto* lit = dynamic_cast<const LiteralExpr*>(expr)) {
        node->kind  = Kind::Literal;
        node->value = IRValue::from_literal(*lit);
        return node;
    }
    if (const auto* attr = dynamic_cast<const AttributeExpr*>(expr)) {
        node->kind      = Kind::Attribute;
        node->attribute = attr->dotted();
        return node;
    }
    if (const auto* call = dynamic_cast<const FunctionCallExpr*>(expr)) {
        node->kind      = Kind::FunctionCall;
        node->attribute = call->name;
        for (const auto& arg : call->args)
            node->children.push_back(lower(arg.get()));
        return node;
    }
    if (const auto* un = dynamic_cast<const UnaryExpr*>(expr)) {
        node->kind = Kind::UnaryNot;
        node->children.push_back(lower(un->operand.get()));
        return node;
    }
    if (const auto* bin = dynamic_cast<const BinaryExpr*>(expr)) {
        if (bin->op == TokenKind::AND) node->kind = Kind::BinaryAnd;
        else if (bin->op == TokenKind::OR) node->kind = Kind::BinaryOr;
        else {
            node->kind = Kind::Comparison;
            node->op   = std::string(token_kind_name(bin->op));
            // Token display names include quotes; executable IR operators do not.
            if (node->op.size() >= 2 && node->op.front() == '\'' && node->op.back() == '\'')
                node->op = node->op.substr(1, node->op.size() - 2);
        }
        node->children.push_back(lower(bin->lhs.get()));
        node->children.push_back(lower(bin->rhs.get()));
        return node;
    }
    if (const auto* grp = dynamic_cast<const GroupExpr*>(expr)) {
        return lower(grp->inner.get());
    }
    return nullptr;
}

// ===========================================================================
// IRRule serialisation
// ===========================================================================

static std::string action_to_json(RuleAction a) {
    return a == RuleAction::ALLOW ? "\"ALLOW\"" : "\"DENY\"";
}

static std::string method_to_json(HttpMethod m) {
    return std::format("\"{}\"", http_method_name(m));
}

std::string IRRule::to_json(int indent) const {
    std::ostringstream o;
    const std::string I  = indent_str(indent);
    const std::string I2 = indent_str(indent + 1);
    o << "{\n";
    o << I2 << "\"id\": "            << id           << ",\n";
    o << I2 << "\"action\": "        << action_to_json(action) << ",\n";
    o << I2 << "\"method\": "        << method_to_json(method) << ",\n";
    o << I2 << "\"route\": \""       << route        << "\",\n";
    o << I2 << "\"role\": \""        << role         << "\",\n";
    o << I2 << "\"requireAuth\": "   << (require_auth ? "true" : "false");
    if (condition && *condition) {
        o << ",\n" << I2 << "\"condition\": " << (*condition)->to_json(indent + 1);
    }
    o << "\n" << I << "}";
    return o.str();
}

// ===========================================================================
// IRFieldRef / IRFieldRule serialisation
// ===========================================================================

std::string IRFieldRule::to_json(int indent) const {
    std::ostringstream o;
    const std::string I  = indent_str(indent);
    const std::string I2 = indent_str(indent + 1);
    o << "{\n";
    o << I2 << "\"id\": "       << id          << ",\n";
    o << I2 << "\"action\": "   << action_to_json(action) << ",\n";
    o << I2 << "\"route\": \""  << route       << "\",\n";
    o << I2 << "\"role\": \""   << role        << "\",\n";
    o << I2 << "\"fields\": [";
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i) o << ", ";
        if (!fields[i].resource.empty())
            o << "\"" << fields[i].resource << "." << fields[i].field << "\"";
        else
            o << "\"" << fields[i].field << "\"";
    }
    o << "]\n" << I << "}";
    return o.str();
}

// ===========================================================================
// IRRole serialisation
// ===========================================================================

std::string IRRole::to_json(int indent) const {
    std::ostringstream o;
    const std::string I  = indent_str(indent);
    const std::string I2 = indent_str(indent + 1);
    o << "{\n";
    o << I2 << "\"name\": \"" << name << "\"";
    if (!extends_list.empty()) {
        o << ",\n" << I2 << "\"extends\": [";
        for (std::size_t i = 0; i < extends_list.size(); ++i) {
            if (i) o << ", ";
            o << "\"" << extends_list[i] << "\"";
        }
        o << "]";
    }
    if (!permissions.empty()) {
        o << ",\n" << I2 << "\"permissions\": [";
        for (std::size_t i = 0; i < permissions.size(); ++i) {
            if (i) o << ", ";
            o << "\"" << permissions[i] << "\"";
        }
        o << "]";
    }
    if (!description.empty())
        o << ",\n" << I2 << "\"description\": " << json_string(description);
    o << "\n" << I << "}";
    return o.str();
}

// ===========================================================================
// IRResource / IRField serialisation
// ===========================================================================

const IRField* IRResource::find_field(const std::string& n) const {
    for (const auto& f : fields)
        if (f.name == n) return &f;
    return nullptr;
}

std::string IRResource::to_json(int indent) const {
    std::ostringstream o;
    const std::string I  = indent_str(indent);
    const std::string I2 = indent_str(indent + 1);
    o << "{\n";
    o << I2 << "\"name\": \"" << name << "\",\n";
    o << I2 << "\"fields\": [\n";
    for (std::size_t i = 0; i < fields.size(); ++i) {
        const auto& f = fields[i];
        o << I2 << "  {"
          << "\"name\": \"" << f.name << "\","
          << "\"type\": \"" << ir_type_name(f.type) << "\","
          << "\"required\": " << (f.required ? "true" : "false") << ","
          << "\"sensitive\": " << (f.sensitive ? "true" : "false")
          << "}";
        if (i + 1 < fields.size()) o << ",";
        o << "\n";
    }
    o << I2 << "]\n" << I << "}";
    return o.str();
}

// ===========================================================================
// IREndpoint serialisation
// ===========================================================================

std::string IREndpoint::to_json(int indent) const {
    std::ostringstream o;
    const std::string I  = indent_str(indent);
    const std::string I2 = indent_str(indent + 1);
    o << "{\n";
    o << I2 << "\"route\": \""      << route       << "\",\n";
    o << I2 << "\"requireAuth\": "  << (require_auth ? "true" : "false") << ",\n";
    o << I2 << "\"hasRateLimit\": " << (has_rate_limit ? "true" : "false");
    if (has_rate_limit)
        o << ",\n" << I2 << "\"rateLimit\": {"
          << "\"rate\": " << rate_limit_rate
          << ", \"unit\": \"" << rate_limit_unit << "\"}";
    if (!description.empty())
        o << ",\n" << I2 << "\"description\": " << json_string(description);
    o << "\n" << I << "}";
    return o.str();
}

// ===========================================================================
// IRInvariant serialisation
// ===========================================================================

std::string IRInvariant::to_json(int indent) const {
    std::ostringstream o;
    const std::string I  = indent_str(indent);
    const std::string I2 = indent_str(indent + 1);
    o << "{\n";
    o << I2 << "\"name\": \"" << name << "\"";
    if (condition)
        o << ",\n" << I2 << "\"condition\": " << condition->to_json(indent + 1);
    o << "\n" << I << "}";
    return o.str();
}

// ===========================================================================
// IROwnershipRule serialisation
// ===========================================================================

std::string IROwnershipRule::to_json(int indent) const {
    std::ostringstream o;
    const std::string I  = indent_str(indent);
    const std::string I2 = indent_str(indent + 1);
    o << "{\n";
    o << I2 << "\"ownerRole\": \"" << owner_role << "\",\n";
    o << I2 << "\"resource\": \""  << resource   << "\",\n";
    o << I2 << "\"actions\": [";
    for (std::size_t i = 0; i < actions.size(); ++i) {
        if (i) o << ", ";
        o << "\"" << actions[i] << "\"";
    }
    o << "]\n" << I << "}";
    return o.str();
}

// ===========================================================================
// IRModule – serialisation + lookup
// ===========================================================================

static void emit_array(std::ostringstream& o,
                       const std::string& key,
                       const auto& items, int indent) {
    const std::string I  = indent_str(indent);
    const std::string I2 = indent_str(indent + 1);
    o << I << "\"" << key << "\": [\n";
    bool first = true;
    for (const auto& item : items) {
        if (!first) o << ",\n";
        o << I2 << item.to_json(indent + 1);
        first = false;
    }
    o << "\n" << I << "]";
}

std::string IRModule::to_json() const {
    std::ostringstream o;
    o << "{\n";
    o << "  \"version\": " << json_string(version) << ",\n";

    // imports
    o << "  \"imports\": [";
    for (std::size_t i = 0; i < imports.size(); ++i) {
        if (i) o << ", ";
        o << "\"" << imports[i] << "\"";
    }
    o << "],\n";

    emit_array(o, "roles",          roles,          1); o << ",\n";
    emit_array(o, "resources",      resources,      1); o << ",\n";
    emit_array(o, "endpoints",      endpoints,      1); o << ",\n";
    emit_array(o, "rules",          rules,          1); o << ",\n";
    emit_array(o, "fieldRules",     field_rules,    1); o << ",\n";
    emit_array(o, "invariants",     invariants,     1); o << ",\n";
    emit_array(o, "ownershipRules", ownership_rules,1); o << "\n";

    o << "}\n";
    return o.str();
}

const IRRole*     IRModule::find_role(const std::string& name) const {
    for (const auto& r : roles)
        if (r.name == name) return &r;
    return nullptr;
}
const IRResource* IRModule::find_resource(const std::string& name) const {
    for (const auto& r : resources)
        if (r.name == name) return &r;
    return nullptr;
}
const IREndpoint* IRModule::find_endpoint(const std::string& route) const {
    for (const auto& e : endpoints)
        if (e.route == route) return &e;
    return nullptr;
}

// ===========================================================================
// IRLowering
// ===========================================================================

bool IRLowering::is_sensitive_field(const std::string& name) {
    static const std::unordered_set<std::string> kSensitive = {
        "password", "password_hash", "ssn", "social_security",
        "credit_card", "cvv", "pin", "secret", "token", "api_key",
        "private_key", "secret_key",
    };
    // case-insensitive prefix/suffix check
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
    if (kSensitive.count(lower)) return true;
    for (const auto& k : kSensitive)
        if (lower.find(k) != std::string::npos) return true;
    return false;
}

IRModule IRLowering::lower(const Program& prog,
                            const SemanticAnalyzer& /*sem*/) {
    mod_ = IRModule{};
    next_rule_id_ = 1;
    prog.accept_all(*this);
    return std::move(mod_);
}

void IRLowering::visit(const VersionDecl& v) {
    mod_.version = v.version;
}

void IRLowering::visit(const ImportDecl& imp) {
    mod_.imports.push_back(imp.path);
}

void IRLowering::visit(const RoleDecl& r) {
    IRRole ir;
    ir.name         = r.name;
    ir.extends_list = r.extends_list;
    ir.span         = r.span;
    for (const auto& prop : r.properties) {
        if (prop.kind == RoleDecl::Property::Kind::Description)
            ir.description = prop.description;
        else
            for (const auto& p : prop.permissions)
                ir.permissions.push_back(p);
    }
    mod_.roles.push_back(std::move(ir));
}

void IRLowering::visit(const ResourceDecl& r) {
    IRResource ir;
    ir.name = r.name;
    ir.span = r.span;
    for (const auto& f : r.fields) {
        IRField field;
        field.name      = f.name;
        field.type      = ir_type_from_string(f.type);
        field.sensitive = is_sensitive_field(f.name);
        field.span      = f.span;
        for (const auto& c : f.constraints) {
            if (c.kind == ResourceField::Constraint::Kind::Required)
                field.required = true;
            if (c.kind == ResourceField::Constraint::Kind::Owner)
                field.is_owner_field = true;
        }
        ir.fields.push_back(std::move(field));
    }
    mod_.resources.push_back(std::move(ir));
}

void IRLowering::visit(const EndpointDecl& ep) {
    IREndpoint ir;
    ir.route        = ep.route.to_string();
    ir.require_auth = ep.require_auth;
    ir.span         = ep.span;
    if (ep.rate_limit.has_value()) {
        ir.has_rate_limit    = true;
        ir.rate_limit_rate   = ep.rate_limit->rate;
        ir.rate_limit_unit   = ep.rate_limit->unit;
    }
    if (ep.description.has_value())
        ir.description = *ep.description;
    mod_.endpoints.push_back(std::move(ir));
}

void IRLowering::visit(const RuleStmt& rule) {
    bool ra = false;
    // Inherit require_auth from matching endpoint declaration
    const IREndpoint* ep = mod_.find_endpoint(rule.route.to_string());
    if (ep) ra = ep->require_auth;

    for (const auto& role : rule.roles) {
        IRRule ir;
        ir.id           = next_rule_id_++;
        ir.action       = rule.action;
        ir.method       = rule.method;
        ir.route        = rule.route.to_string();
        ir.role         = role;
        ir.require_auth = ra;
        ir.span         = rule.span;
        if (rule.condition)
            ir.condition = IRCondition::lower(rule.condition.get());
        mod_.rules.push_back(std::move(ir));
    }
}

void IRLowering::visit(const FieldPermissionStmt& fp) {
    for (const auto& role : fp.roles) {
        IRFieldRule ir;
        ir.id     = next_rule_id_++;
        ir.action = fp.action;
        ir.route  = fp.route.to_string();
        ir.role   = role;
        ir.span   = fp.span;
        for (const auto& fa : fp.fields) {
            IRFieldRef ref;
            ref.resource = fa.resource;
            ref.field    = fa.field;
            ref.span     = fa.span;
            ir.fields.push_back(std::move(ref));
        }
        mod_.field_rules.push_back(std::move(ir));
    }
}

void IRLowering::visit(const OwnershipRule& own) {
    IROwnershipRule ir;
    ir.owner_role = own.owner_role;
    ir.actions    = own.actions;
    ir.resource   = own.resource;
    ir.span       = own.span;
    mod_.ownership_rules.push_back(std::move(ir));
}

void IRLowering::visit(const InvariantDecl& inv) {
    IRInvariant ir;
    ir.name      = inv.name;
    ir.span      = inv.span;
    if (inv.condition)
        ir.condition = IRCondition::lower(inv.condition.get());
    mod_.invariants.push_back(std::move(ir));
}

// ===========================================================================
// IRVerifier
// ===========================================================================

IRVerifyResult IRVerifier::verify(const IRModule& mod) {
    IRVerifyResult r;
    check_roles(mod, r);
    check_resources(mod, r);
    check_rules(mod, r);
    check_field_rules(mod, r);
    check_invariants(mod, r);
    check_ownership(mod, r);
    return r;
}

void IRVerifier::check_roles(const IRModule& mod, IRVerifyResult& r) {
    std::unordered_set<std::string> seen;
    for (const auto& role : mod.roles) {
        if (role.name.empty()) {
            r.add_error("IR: role with empty name");
            continue;
        }
        if (seen.count(role.name)) {
            r.add_error(std::format("IR: duplicate role '{}'", role.name));
        }
        seen.insert(role.name);

        // Parent references
        for (const auto& parent : role.extends_list) {
            if (!mod.find_role(parent)) {
                // Not an IR error if possibly from an import – warn only
                r.add_warning(std::format("IR: role '{}' extends undeclared parent '{}'",
                                          role.name, parent));
            }
        }
    }
}

void IRVerifier::check_resources(const IRModule& mod, IRVerifyResult& r) {
    std::unordered_set<std::string> seen;
    for (const auto& res : mod.resources) {
        if (res.name.empty()) { r.add_error("IR: resource with empty name"); continue; }
        if (seen.count(res.name))
            r.add_error(std::format("IR: duplicate resource '{}'", res.name));
        seen.insert(res.name);

        std::unordered_set<std::string> field_names;
        for (const auto& f : res.fields) {
            if (f.name.empty()) r.add_error(std::format("IR: field with empty name in resource '{}'", res.name));
            if (field_names.count(f.name))
                r.add_error(std::format("IR: duplicate field '{}' in resource '{}'", f.name, res.name));
            field_names.insert(f.name);
        }
    }
}

void IRVerifier::check_rules(const IRModule& mod, IRVerifyResult& r) {
    std::unordered_set<uint32_t> seen_ids;
    for (const auto& rule : mod.rules) {
        if (rule.id == 0) r.add_error("IR: rule with id=0");
        if (seen_ids.count(rule.id))
            r.add_error(std::format("IR: duplicate rule id {}", rule.id));
        seen_ids.insert(rule.id);
        if (rule.route.empty()) r.add_error(std::format("IR: rule {} has empty route", rule.id));
        if (rule.role.empty())  r.add_error(std::format("IR: rule {} has empty role", rule.id));
    }
}

void IRVerifier::check_field_rules(const IRModule& mod, IRVerifyResult& r) {
    for (const auto& fr : mod.field_rules) {
        if (fr.fields.empty())
            r.add_warning(std::format("IR: field rule {} has no fields", fr.id));
        if (fr.role.empty())
            r.add_error(std::format("IR: field rule {} has empty role", fr.id));
    }
}

void IRVerifier::check_invariants(const IRModule& mod, IRVerifyResult& r) {
    std::unordered_set<std::string> seen;
    for (const auto& inv : mod.invariants) {
        if (inv.name.empty()) r.add_error("IR: invariant with empty name");
        if (seen.count(inv.name))
            r.add_error(std::format("IR: duplicate invariant '{}'", inv.name));
        seen.insert(inv.name);
        if (!inv.condition)
            r.add_warning(std::format("IR: invariant '{}' has no condition", inv.name));
    }
}

void IRVerifier::check_ownership(const IRModule& mod, IRVerifyResult& r) {
    for (const auto& own : mod.ownership_rules) {
        if (own.owner_role.empty())
            r.add_error("IR: ownership rule has empty owner role");
        if (own.resource.empty())
            r.add_error("IR: ownership rule has empty resource");
        if (!mod.find_resource(own.resource)) {
            r.add_warning(std::format("IR: ownership rule references undeclared resource '{}'",
                                      own.resource));
        }
    }
}

} // namespace safeapi
